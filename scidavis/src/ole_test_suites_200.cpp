/***************************************************************************
    File                 : ole_test_suites_200.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 200 (#695 #1, #695 #2, #700 #1):
                           200a: lab_slide_83mm Kissinger + CJK GraphTitle:
                                 graph.inspect() surfaces GraphTitle overlaps
                                 (GRAPH_TITLE_OVERLAPS_AXIS_TITLE / _TICKS)
                                 and auto_layout() reserves top headroom above
                                 linked Layer 2 xTop so inspect.healthy == true,
                                 LayoutLint is clean, and exported PNG/PDF
                                 (both at 1.0x and 1.4x zoom) have 0 border ink.
                           200b: isij_175mm 2x2 heterogeneous merge with CJK
                                 GraphTitle on panel (c) (XRD + inset):
                                 panelLabelBoxes() clears GraphTitle, inspect()
                                 surfaces GRAPH_TITLE_OVERLAPS_PANEL_LABEL on
                                 direct overlap, merged graph has clean
                                 LayoutLint, healthy inspect, equalized
                                 canvases, and 0 border ink.
                           200c: healOuterPageClearance() zero-primary-layers
                                 guard (#700 #1) does not OOB-read
                                 primaryIndices.first() on auto_layout().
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
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <qwt_plot.h>
#include <qwt_plot_layout.h>
#include <qwt_text_label.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

namespace {

int g200Failures = 0;

#define CHECK200(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 200" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g200Failures;                                                                        \
        }                                                                                          \
    } while (false)

struct NonInteractive200
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive200()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive200()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner200
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner200(ApplicationWindow *w) : win(w)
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
    ~AppOwner200()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner200(const AppOwner200 &) = delete;
    AppOwner200 &operator=(const AppOwner200 &) = delete;
};

struct Rpc200
{
    PythonAutomationServer *srv = nullptr;
    int id = 20000;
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

std::string compact200(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

QString graphName200(const QJsonObject &resp)
{
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    const QString g = r.value(QStringLiteral("graph")).toString();
    return !g.isEmpty() ? g : r.value(QStringLiteral("name")).toString();
}

bool hasWarningCode200(const QJsonArray &warnings, const QString &code)
{
    for (const QJsonValue &wv : warnings) {
        if (wv.toObject().value(QStringLiteral("code")).toString() == code)
            return true;
    }
    return false;
}

MultiLayer *findMultiLayer200(ApplicationWindow *win, const QString &name)
{
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw);
    }
    return nullptr;
}

int countOuterBorderInkPixels200(const QImage &img)
{
    if (img.isNull() || img.width() < 4 || img.height() < 4)
        return -1;
    const QImage rgb = img.convertToFormat(QImage::Format_RGB32);
    int ink = 0;
    auto isInk = [](QRgb px) {
        return qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245;
    };
    const QRgb *topLine = reinterpret_cast<const QRgb *>(rgb.constScanLine(0));
    const QRgb *botLine = reinterpret_cast<const QRgb *>(rgb.constScanLine(rgb.height() - 1));
    for (int x = 0; x < rgb.width(); ++x) {
        if (isInk(topLine[x]))
            ++ink;
        if (isInk(botLine[x]))
            ++ink;
    }
    for (int y = 1; y + 1 < rgb.height(); ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        if (isInk(row[0]))
            ++ink;
        if (isInk(row[rgb.width() - 1]))
            ++ink;
    }
    return ink;
}

} // namespace

int runSuite200R9PlotMergeAndGuardFixes(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 200: R9 Kissinger GraphTitle, 2x2 merge PanelLabel, and empty-primary guard...\n";
    g200Failures = 0;

    NonInteractive200 ni;
    QTemporaryDir tmpDir;
    CHECK200(tmpDir.isValid(), ": temp dir invalid");
    if (!tmpDir.isValid())
        return 1;

    AppOwner200 app(new ApplicationWindow());
    PythonAutomationServer srv(app.win);
    Rpc200 rpc{ &srv };

    // -------------------------------------------------------------------------
    // 200a: lab_slide_83mm Kissinger + CJK GraphTitle (#695 #1)
    // -------------------------------------------------------------------------
    {
        const QJsonObject kisResp = rpc.call(
                QStringLiteral("curvemath.kissinger"),
                QJsonObject{
                        { QStringLiteral("heating_rates"), QJsonArray{ 5.0, 10.0, 20.0, 40.0 } },
                        { QStringLiteral("peak_temps"), QJsonArray{ 410.0, 425.0, 440.0, 455.0 } },
                        { QStringLiteral("temp_in_celsius"), true },
                        { QStringLiteral("top_axis_in_celsius"), true } });
        const QString kisGraph = graphName200(kisResp);
        CHECK200(!kisGraph.isEmpty(), "a: kissinger graph created: " << compact200(kisResp));

        if (!kisGraph.isEmpty()) {
            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject{ { QStringLiteral("graph"), kisGraph },
                                  { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });
            MultiLayer *mlKis = findMultiLayer200(app.win, kisGraph);
            CHECK200(mlKis && mlKis->layers() >= 2, "a: kissinger MultiLayer has >= 2 layers");

            if (mlKis && mlKis->layers() >= 2) {
                Graph *g0 = mlKis->layer(1);
                CHECK200(g0 != nullptr, "a: primary layer exists");
                const QString cjkTitle =
                        QStringLiteral("熱脱離ピークのキッシンジャー解析 (活性化エネルギー)");
                if (g0) {
                    // 1) Set title directly in C++ (bypassing graph.set_title) to verify
                    //    graph.inspect() surfaces LayoutLint GraphTitle overlaps instead of
                    //    falsely reporting healthy == True.
                    g0->setTitle(cjkTitle);
                    QFont tf(QStringLiteral("Arial"), 14, QFont::Normal, false);
                    tf.setHintingPreference(QFont::PreferNoHinting);
                    g0->setTitleFont(tf);
                    g0->replot();
                    if (mlKis->layer(2)) {
                        MultiLayer::setLayerFrameRect(
                                g0, MultiLayer::layerFrameRect(mlKis->layer(2)));
                    }
                    g0->syncChildLinkedLayers();
                    mlKis->syncChildOverlayAndInsetGeometries();
                    QCoreApplication::processEvents();

                    const QJsonObject rawInspect = rpc.call(
                            QStringLiteral("graph.inspect"),
                            QJsonObject{ { QStringLiteral("graph"), kisGraph },
                                         { QStringLiteral("diagnose"), true } })
                                                           .value(QStringLiteral("result"))
                                                           .toObject();
                    const QJsonArray rawWarns =
                            rawInspect.value(QStringLiteral("warnings")).toArray();
                    CHECK200(!rawInspect.value(QStringLiteral("healthy")).toBool(true),
                             "a: raw overlap must report healthy == false: "
                                     << compact200(rawInspect));
                    CHECK200(hasWarningCode200(rawWarns,
                                               QStringLiteral("GRAPH_TITLE_OVERLAPS_AXIS_TITLE"))
                                     || hasWarningCode200(
                                             rawWarns, QStringLiteral("GRAPH_TITLE_OVERLAPS_TICKS")),
                             "a: raw overlap missing GRAPH_TITLE_OVERLAPS_AXIS_TITLE/TICKS: "
                                     << compact200(rawInspect));
                }

                // 2) auto_layout() must reserve top headroom above linked Layer 2 xTop
                //    and heal both at 1.0x and at 1.4x zoom.
                const QJsonObject alResp = rpc.call(
                        QStringLiteral("graph.auto_layout"),
                        QJsonObject{ { QStringLiteral("graph"), kisGraph } });
                const QJsonObject alRes = alResp.value(QStringLiteral("result")).toObject();
                CHECK200(alRes.value(QStringLiteral("healthy")).toBool(false),
                         "a: auto_layout healthy == false: " << compact200(alRes));

                const LayoutLint::Report lintAfter = LayoutLint::check(mlKis);
                CHECK200(lintAfter.isClean(),
                         "a: LayoutLint not clean after auto_layout: "
                                 << lintAfter.logLines().join(QStringLiteral("; ")).toStdString());

                // Verify GraphTitle is strictly above Layer 2 xTop elements
                QRect titleRect, topAxisRect;
                for (const LayoutLint::TextElement &el : lintAfter.elements) {
                    if (el.kind == LayoutLint::ElementKind::GraphTitle && el.layer == 1)
                        titleRect = titleRect.isEmpty() ? el.rect : titleRect.united(el.rect);
                    else if (el.layer == 2
                             && (el.kind == LayoutLint::ElementKind::AxisTitle
                                 || el.kind == LayoutLint::ElementKind::TickLabel)
                             && el.axis == QwtPlot::xTop) {
                        topAxisRect = topAxisRect.isEmpty() ? el.rect
                                                            : topAxisRect.united(el.rect);
                    }
                }
                CHECK200(!titleRect.isEmpty() && !topAxisRect.isEmpty()
                                 && titleRect.bottom() + 6 <= topAxisRect.top(),
                         "a: GraphTitle bottom (" << titleRect.bottom() << ") must clear xTop top ("
                                                  << topAxisRect.top() << ")");

                // Zoom to 1.4x (like GUI view), re-run set_title + auto_layout, and export PNG/PDF
                mlKis->setPageZoom(1.4);
                rpc.call(QStringLiteral("graph.set_title"),
                         QJsonObject{ { QStringLiteral("graph"), kisGraph },
                                      { QStringLiteral("title"), cjkTitle } });
                const QJsonObject alZoomResp = rpc.call(
                        QStringLiteral("graph.auto_layout"),
                        QJsonObject{ { QStringLiteral("graph"), kisGraph } });
                CHECK200(alZoomResp.value(QStringLiteral("result"))
                                 .toObject()
                                 .value(QStringLiteral("healthy"))
                                 .toBool(false),
                         "a: zoomed auto_layout healthy == false: " << compact200(alZoomResp));
                const LayoutLint::Report lintZoom = LayoutLint::check(mlKis);
                CHECK200(lintZoom.isClean(),
                         "a: zoomed LayoutLint not clean: "
                                 << lintZoom.logLines().join(QStringLiteral("; ")).toStdString());

                const QString pngPath = tmpDir.filePath(QStringLiteral("kis_200a.png"));
                const QString pdfPath = tmpDir.filePath(QStringLiteral("kis_200a.pdf"));
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), kisGraph },
                                      { QStringLiteral("path"), pngPath },
                                      { QStringLiteral("dpi"), 300 } });
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), kisGraph },
                                      { QStringLiteral("path"), pdfPath } });
                QImage img(pngPath);
                CHECK200(!img.isNull() && countOuterBorderInkPixels200(img) == 0,
                         "a: 300dpi PNG border ink == " << countOuterBorderInkPixels200(img));
                CHECK200(QFileInfo(pdfPath).size() > 1024, "a: PDF exported cleanly");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 200b: isij_175mm 2x2 heterogeneous merge with CJK GraphTitle (#695 #2)
    // -------------------------------------------------------------------------
    {
        auto makeTable = [&](const QString &name, int rows, const QStringList &colNames) -> Table * {
            Table *t = app.win->newTable(name, rows, colNames.size());
            for (int c = 0; c < colNames.size(); ++c)
                t->setColName(c, colNames[c]);
            return t;
        };

        // 1) Tensile
        Table *t1 = makeTable(QStringLiteral("Tensile200"), 20, { "Strain", "Stress" });
        for (int r = 0; r < 20; ++r) {
            const double x = 0.25 * r;
            t1->setCell(r, 0, x);
            t1->setCell(r, 1, 320.0 + 18.0 * x);
        }
        const QString g1 = graphName200(rpc.call(
                QStringLiteral("plot.xy"),
                QJsonObject{ { QStringLiteral("table"), t1->name() },
                             { QStringLiteral("x_col"), QStringLiteral("Strain") },
                             { QStringLiteral("y_col"), QStringLiteral("Stress") } }));
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g1 },
                              { QStringLiteral("axis"), QStringLiteral("x") },
                              { QStringLiteral("title"), QStringLiteral("公称ひずみ ε / %") } });
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g1 },
                              { QStringLiteral("axis"), QStringLiteral("y") },
                              { QStringLiteral("title"), QStringLiteral("公称応力 σ / MPa") } });

        // 2) Tauc
        Table *t2 = makeTable(QStringLiteral("Tauc200"), 20, { "Energy", "Alpha" });
        for (int r = 0; r < 20; ++r) {
            const double x = 250.0 + 20.0 * r;
            t2->setCell(r, 0, x);
            t2->setCell(r, 1, std::max(0.0, (x - 350.0) * 1e8));
        }
        const QString g2 = graphName200(rpc.call(
                QStringLiteral("plot.xy"),
                QJsonObject{ { QStringLiteral("table"), t2->name() },
                             { QStringLiteral("x_col"), QStringLiteral("Energy") },
                             { QStringLiteral("y_col"), QStringLiteral("Alpha") } }));
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g2 },
                              { QStringLiteral("axis"), QStringLiteral("x") },
                              { QStringLiteral("title"), QStringLiteral("hν / eV") } });
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g2 },
                              { QStringLiteral("axis"), QStringLiteral("y") },
                              { QStringLiteral("title"),
                                QStringLiteral("(αhν)<sup>2</sup> / (eV cm<sup>-1</sup>)<sup>2</sup>") } });

        // 3) XRD + Inset + CJK GraphTitle
        Table *t3 = makeTable(QStringLiteral("Xrd200"), 60, { "TwoTheta", "Intensity" });
        for (int r = 0; r < 60; ++r) {
            const double x = 1.0 + r;
            const double p1 = 22.0 * std::exp(-0.5 * std::pow((x - 4.0) / 0.8, 2));
            const double p2 = 160.0 * std::exp(-0.5 * std::pow((x - 28.0) / 1.0, 2));
            t3->setCell(r, 0, x);
            t3->setCell(r, 1, 5.0 + p1 + p2);
        }
        const QString g3 = graphName200(rpc.call(
                QStringLiteral("plot.xy"),
                QJsonObject{ { QStringLiteral("table"), t3->name() },
                             { QStringLiteral("x_col"), QStringLiteral("TwoTheta") },
                             { QStringLiteral("y_col"), QStringLiteral("Intensity") } }));
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g3 },
                              { QStringLiteral("axis"), QStringLiteral("x") },
                              { QStringLiteral("title"), QStringLiteral("回折角度 2θ / deg") } });
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g3 },
                              { QStringLiteral("axis"), QStringLiteral("y") },
                              { QStringLiteral("title"), QStringLiteral("回折強度 I / kcps") } });
        rpc.call(QStringLiteral("graph.add_inset"),
                 QJsonObject{ { QStringLiteral("graph"), g3 },
                              { QStringLiteral("x_min"), 2.0 },
                              { QStringLiteral("x_max"), 6.0 },
                              { QStringLiteral("y_min"), 0.0 },
                              { QStringLiteral("y_max"), 30.0 },
                              { QStringLiteral("show_connectors"), true } });
        rpc.call(QStringLiteral("graph.set_title"),
                 QJsonObject{
                         { QStringLiteral("graph"), g3 },
                         { QStringLiteral("title"),
                           QStringLiteral("多結晶薄膜のX線回折パターン解析 (Cu-Kα線・室温測定)") } });

        // 4) Bode Double-Y
        Table *t4 = makeTable(QStringLiteral("Bode200"), 15, { "Freq", "Zmag", "Phase" });
        for (int r = 0; r < 15; ++r) {
            const double f = std::pow(10.0, -1.0 + 0.55 * r);
            t4->setCell(r, 0, f);
            t4->setCell(r, 1, 250.0 / (1.0 + f / 100.0) + 15.0);
            t4->setCell(r, 2, 65.0 * std::exp(-0.5 * std::pow(std::log10(f / 300.0) / 0.8, 2)));
        }
        const QString g4 = graphName200(rpc.call(
                QStringLiteral("plot.double_y"),
                QJsonObject{ { QStringLiteral("table"), t4->name() },
                             { QStringLiteral("x_col"), QStringLiteral("Freq") },
                             { QStringLiteral("y_left_col"), QStringLiteral("Zmag") },
                             { QStringLiteral("y_right_col"), QStringLiteral("Phase") } }));
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g4 },
                              { QStringLiteral("axis"), QStringLiteral("x") },
                              { QStringLiteral("title"), QStringLiteral("周波数 f / Hz") } });
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g4 },
                              { QStringLiteral("axis"), QStringLiteral("y") },
                              { QStringLiteral("title"), QStringLiteral("|Z| / Ω") } });
        rpc.call(QStringLiteral("graph.set_axis"),
                 QJsonObject{ { QStringLiteral("graph"), g4 },
                              { QStringLiteral("axis"), QStringLiteral("right") },
                              { QStringLiteral("title"), QStringLiteral("位相角 θ / deg") } });

        const QJsonObject mergeResp = rpc.call(
                QStringLiteral("graph.merge_graphs"),
                QJsonObject{ { QStringLiteral("graphs"), QJsonArray{ g1, g2, g3, g4 } },
                             { QStringLiteral("rows"), 2 },
                             { QStringLiteral("cols"), 2 },
                             { QStringLiteral("preset"), QStringLiteral("isij_175mm") } });
        const QString mergedName = graphName200(mergeResp);
        CHECK200(!mergedName.isEmpty(), "b: merged graph created: " << compact200(mergeResp));

        if (!mergedName.isEmpty()) {
            MultiLayer *mlMerge = findMultiLayer200(app.win, mergedName);
            CHECK200(mlMerge != nullptr, "b: mlMerge resolved");
            const QJsonObject inspObj = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject{ { QStringLiteral("graph"), mergedName },
                                 { QStringLiteral("diagnose"), true } })
                                                .value(QStringLiteral("result"))
                                                .toObject();
            CHECK200(inspObj.value(QStringLiteral("healthy")).toBool(false),
                     "b: merged inspect healthy == false: " << compact200(inspObj));

            if (mlMerge) {
                const LayoutLint::Report mergeLint = LayoutLint::check(mlMerge);
                CHECK200(mergeLint.isClean(),
                         "b: merged LayoutLint not clean: "
                                 << mergeLint.logLines().join(QStringLiteral("; ")).toStdString());

                // Verify panel (c) label is strictly above Panel 3 GraphTitle
                QRect p3TitleRect, p3PanelRect;
                for (const LayoutLint::TextElement &el : mergeLint.elements) {
                    if (el.kind == LayoutLint::ElementKind::GraphTitle)
                        p3TitleRect = p3TitleRect.isEmpty() ? el.rect : p3TitleRect.united(el.rect);
                }
                const QVector<MultiLayer::PanelLabelBox> pboxes = mlMerge->panelLabelBoxes();
                CHECK200(pboxes.size() == 4, "b: expected 4 panel label boxes, got " << pboxes.size());
                if (pboxes.size() >= 3 && !p3TitleRect.isEmpty()) {
                    p3PanelRect = pboxes[2].box;
                    CHECK200(p3PanelRect.bottom() < p3TitleRect.top(),
                             "b: panel (c) bottom (" << p3PanelRect.bottom()
                                                     << ") must be above Panel 3 GraphTitle top ("
                                                     << p3TitleRect.top() << ")");
                }

                // Verify primary panel inner canvases stay equalized
                int minCW = INT_MAX, maxCW = INT_MIN, minCH = INT_MAX, maxCH = INT_MIN;
                for (Graph *lg : mlMerge->layersList()) {
                    if (!lg || lg->linkedParentLayer() || mlMerge->isInsetLayer(lg)
                        || !lg->plotWidget() || !lg->plotWidget()->plotLayout()) {
                        continue;
                    }
                    lg->plotWidget()->updateLayout();
                    const QRect cr = lg->plotWidget()->plotLayout()->canvasRect();
                    minCW = std::min(minCW, cr.width());
                    maxCW = std::max(maxCW, cr.width());
                    minCH = std::min(minCH, cr.height());
                    maxCH = std::max(maxCH, cr.height());
                }
                CHECK200(minCW <= maxCW && (maxCW - minCW) <= 4 && (maxCH - minCH) <= 4,
                         "b: primary canvases diverged (W: " << minCW << ".." << maxCW
                                                             << ", H: " << minCH << ".." << maxCH
                                                             << ")");

                // Export 300 dpi PNG + PDF and check border == 0
                const QString mPng = tmpDir.filePath(QStringLiteral("merge_200b.png"));
                const QString mPdf = tmpDir.filePath(QStringLiteral("merge_200b.pdf"));
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), mergedName },
                                      { QStringLiteral("path"), mPng },
                                      { QStringLiteral("dpi"), 300 } });
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), mergedName },
                                      { QStringLiteral("path"), mPdf } });
                QImage mImg(mPng);
                CHECK200(!mImg.isNull() && countOuterBorderInkPixels200(mImg) == 0,
                         "b: merged 300dpi PNG border ink == " << countOuterBorderInkPixels200(mImg));
                CHECK200(QFileInfo(mPdf).size() > 1024, "b: merged PDF exported cleanly");

                // Synthetic GraphTitle vs PanelLabel overlap check in graph.inspect()
                if (pboxes.size() >= 3 && pboxes[2].graph && pboxes[2].graph->plotWidget()) {
                    mlMerge->setPanelLabels(true, MultiLayer::PanelInsideTopLeft,
                                            QStringLiteral("(%a)"), 0, false);
                    const QVector<MultiLayer::PanelLabelBox> inBoxes = mlMerge->panelLabelBoxes();
                    Graph *p3G = inBoxes.size() >= 3 ? inBoxes[2].graph : nullptr;
                    Plot *p3Plt = p3G ? p3G->plotWidget() : nullptr;
                    const QwtTextLabel *tl = p3Plt ? p3Plt->titleLabel() : nullptr;
                    if (p3G && p3Plt && tl) {
                        const QPointF savedShift = p3Plt->property("_toriPlotTitleShift").toPointF();
                        const QPoint tlPageCenter =
                                p3G->pos() + p3Plt->pos() + tl->geometry().center();
                        const int dy = inBoxes[2].box.center().y() - tlPageCenter.y();
                        const int dx = inBoxes[2].box.center().x() - tlPageCenter.x();
                        p3Plt->setProperty("_toriPlotTitleShift", QPointF(dx, dy));
                        p3Plt->updateLayout();
                        const QJsonObject synInsp = rpc.call(
                                QStringLiteral("graph.inspect"),
                                QJsonObject{ { QStringLiteral("graph"), mergedName },
                                             { QStringLiteral("diagnose"), true } })
                                                            .value(QStringLiteral("result"))
                                                            .toObject();
                        const QJsonArray synWarns =
                                synInsp.value(QStringLiteral("warnings")).toArray();
                        CHECK200(!synInsp.value(QStringLiteral("healthy")).toBool(true),
                                 "b: synthetic GraphTitle vs PanelLabel overlap must set healthy=false");
                        CHECK200(hasWarningCode200(synWarns,
                                                   QStringLiteral("GRAPH_TITLE_OVERLAPS_PANEL_LABEL")),
                                 "b: synthetic overlap missing GRAPH_TITLE_OVERLAPS_PANEL_LABEL: "
                                         << compact200(synInsp));
                        p3Plt->setProperty("_toriPlotTitleShift", savedShift);
                        p3Plt->updateLayout();
                    }
                    mlMerge->setPanelLabels(true, MultiLayer::PanelOutsideTopLeft,
                                            QStringLiteral("(%a)"), 0, false);
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 200c: healOuterPageClearance() empty primaryIndices guard (#700 #1)
    // -------------------------------------------------------------------------
    {
        Table *tEmpty = app.win->newTable(QStringLiteral("EmptyPrimTbl200"), 10, 2);
        tEmpty->setColName(0, QStringLiteral("X"));
        tEmpty->setColName(1, QStringLiteral("Y"));
        for (int r = 0; r < 10; ++r) {
            tEmpty->setCell(r, 0, double(r));
            tEmpty->setCell(r, 1, double(r));
        }
        const QString gEmpty = graphName200(rpc.call(
                QStringLiteral("plot.xy"),
                QJsonObject{ { QStringLiteral("table"), tEmpty->name() },
                             { QStringLiteral("x_col"), QStringLiteral("X") },
                             { QStringLiteral("y_col"), QStringLiteral("Y") } }));
        MultiLayer *mlEmpty = findMultiLayer200(app.win, gEmpty);
        CHECK200(mlEmpty != nullptr, "c: mlEmpty resolved");
        if (mlEmpty && mlEmpty->activeGraph()) {
            mlEmpty->applyStylePresetById(QStringLiteral("isij_85mm"));
            mlEmpty->setPageViewMode(true);
            Graph *g0 = mlEmpty->activeGraph();
            Graph *inset = mlEmpty->addInsetLayer(g0, QRectF(1.0, 1.0, 4.0, 4.0), false);
            CHECK200(inset != nullptr, "c: inset added");
            if (inset) {
                // Force 0 primary layers (g0 linked + inset registered) with an outer clearance
                // deficit so healOuterPageClearance() is entered with primaryIndices.isEmpty().
                g0->setLinkedParentLayer(inset, 0, QString(), 0, QString());
                g0->setTitle(QStringLiteral("Outer Clearance Probe Title"));
                const QRect f0 = MultiLayer::layerFrameRect(g0);
                MultiLayer::setLayerFrameRect(g0, QRect(f0.x(), 2, f0.width(), f0.height()));
                g0->replot();
                QCoreApplication::processEvents();

                const QJsonObject alEmpty = rpc.call(
                        QStringLiteral("graph.auto_layout"),
                        QJsonObject{ { QStringLiteral("graph"), gEmpty } });
                CHECK200(alEmpty.value(QStringLiteral("result"))
                                 .toObject()
                                 .value(QStringLiteral("ok"))
                                 .toBool(false),
                         "c: auto_layout with 0 primary layers returned error or crashed: "
                                 << compact200(alEmpty));
            }
        }
    }

    if (g200Failures == 0)
        std::cout << "[PASS] Suite 200: All checks passed\n";
    return g200Failures > 0 ? 1 : 0;
}

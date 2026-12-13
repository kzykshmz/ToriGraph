/***************************************************************************
    File                 : ole_test_suites_212.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 212 (#871):
                           Linked top-axis + CJK GraphTitle spacing
                           (QwtPlotLayout::spacing() & _toriLinkedTopTitleSpacing)
                           must persist across .sciprj save/reload, PPTX OLE
                           ToriGraphProject extraction/reload, legacy .sciprj
                           reload fallback, and page zoom changes without
                           GRAPH_TITLE_OVERLAPS_AXIS_TITLE or
                           GRAPH_TITLE_OVERLAPS_TICKS.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PptxExport.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <qwt_plot.h>
#include <qwt_plot_layout.h>

#include <cmath>
#include <iostream>

namespace {

int g212Failures = 0;

#define CHECK212(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 212 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g212Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump212(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppGuard212
{
    QPointer<ApplicationWindow> win;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;

    explicit AppGuard212(ApplicationWindow *w)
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
            win->resize(1200, 820);
            win->show();
            pump212(35);
        }
    }

    ~AppGuard212()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win.data();
            win.clear();
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

QJsonObject callRpc212(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 21201;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    const QJsonObject resp = srv.handleRpcRequest(req);
    QCoreApplication::processEvents();
    return resp;
}

std::string compact212(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString();
}

MultiLayer *findMultiLayer212(ApplicationWindow *app, const QString &name)
{
    if (!app)
        return nullptr;
    for (MyWidget *w : app->windowsList()) {
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(w)) {
            if (ml->name() == name)
                return ml;
        }
    }
    return nullptr;
}

int countOuterBorderInkPixels212(const QImage &img)
{
    if (img.isNull() || img.width() < 4 || img.height() < 4)
        return -1;
    const QImage rgba = img.convertToFormat(QImage::Format_RGBA8888);
    int ink = 0;
    auto isInk = [&](int x, int y) {
        const QRgb p = rgba.pixel(x, y);
        const int a = qAlpha(p);
        if (a < 16)
            return false;
        return qRed(p) < 245 || qGreen(p) < 245 || qBlue(p) < 245;
    };
    const int w = rgba.width();
    const int h = rgba.height();
    for (int x = 0; x < w; ++x) {
        if (isInk(x, 0))
            ++ink;
        if (isInk(x, h - 1))
            ++ink;
    }
    for (int y = 1; y + 1 < h; ++y) {
        if (isInk(0, y))
            ++ink;
        if (isInk(w - 1, y))
            ++ink;
    }
    return ink;
}

void verifyReloadedKissinger212(PythonAutomationServer &srv, ApplicationWindow *win,
                                 const QString &graphName, const QString &pngOutPath,
                                 int expectedSpacing, int expectedCanvasTop, const char *label)
{
    MultiLayer *ml = findMultiLayer212(win, graphName);
    CHECK212(ml && ml->layers() >= 2, label << ": reloaded MultiLayer missing or < 2 layers");
    if (!ml || ml->layers() < 2)
        return;

    Graph *g0 = ml->layer(1);
    Graph *g1 = ml->layer(2);
    Plot *p0 = g0 ? g0->plotWidget() : nullptr;
    CHECK212(g0 && g1 && p0 && p0->plotLayout(), label << ": invalid layers");
    if (!g0 || !g1 || !p0 || !p0->plotLayout())
        return;

    CHECK212(g1->linkedParentLayer() == g0, label << ": layer 2 not linked to layer 1");
    CHECK212(p0->property("_toriLinkedTopTitleSpacing").isValid(),
             label << ": _toriLinkedTopTitleSpacing not restored");
    CHECK212(p0->plotLayout()->spacing() == expectedSpacing,
             label << ": plotLayout()->spacing() mismatch (expected=" << expectedSpacing
                   << ", got=" << p0->plotLayout()->spacing() << ")");

    p0->updateLayout();
    const int reloadedCanvasTop = p0->plotLayout()->canvasRect().top();
    CHECK212(std::abs(reloadedCanvasTop - expectedCanvasTop) <= 2,
             label << ": layer 0 canvasRect().top() shifted (expected=" << expectedCanvasTop
                   << ", got=" << reloadedCanvasTop << ")");

    const QJsonObject insp = callRpc212(srv, QStringLiteral("graph.inspect"),
                                        QJsonObject{ { QStringLiteral("graph"), graphName } });
    const QJsonObject inspRes = insp.value(QStringLiteral("result")).toObject();
    CHECK212(inspRes.value(QStringLiteral("healthy")).toBool(),
             label << ": graph.inspect not healthy: " << compact212(inspRes));

    const QJsonObject lint = callRpc212(srv, QStringLiteral("gui.layout_lint"),
                                        QJsonObject{ { QStringLiteral("graph"), graphName } });
    const QJsonObject lintRes = lint.value(QStringLiteral("result")).toObject();
    CHECK212(lintRes.value(QStringLiteral("clean")).toBool(),
             label << ": gui.layout_lint not clean: " << compact212(lintRes));

    const QJsonObject exp = callRpc212(
            srv, QStringLiteral("graph.export"),
            QJsonObject{ { QStringLiteral("graph"), graphName },
                         { QStringLiteral("path"), pngOutPath },
                         { QStringLiteral("dpi"), 300 } });
    CHECK212(!exp.contains(QStringLiteral("error")),
             label << ": graph.export failed: " << compact212(exp));
    CHECK212(countOuterBorderInkPixels212(QImage(pngOutPath)) == 0,
             label << ": PNG outer border ink != 0");
}

} // namespace

int runSuite212LinkedTopTitleReloadFixes(ApplicationWindow * /*mw*/)
{
    g212Failures = 0;
    std::cout << "[INFO] Running Suite 212: #871 linked top-axis + CJK title reload fixes..."
              << std::endl;

    QTemporaryDir tmpDir;
    CHECK212(tmpDir.isValid(), "failed to create temp dir");
    if (!tmpDir.isValid())
        return 1;

    const QString sciprjPath = tmpDir.filePath(QStringLiteral("kissinger_212.sciprj"));
    const QString pptxPath = tmpDir.filePath(QStringLiteral("kissinger_212.pptx"));
    const QString oleSciprjPath = tmpDir.filePath(QStringLiteral("kissinger_212_ole.sciprj"));
    const QString legacySciprjPath = tmpDir.filePath(QStringLiteral("kissinger_212_legacy.sciprj"));

    QString graphName;
    int origSpacing = 0;
    int origCanvasTop = 0;

    // 1. Build Kissinger + lab_slide_83mm + 2-line CJK GraphTitle + auto_layout, then save .sciprj & .pptx
    {
        AppGuard212 app(new ApplicationWindow());
        PythonAutomationServer srv(app.win);

        Table *t = app.win->newTable(QStringLiteral("Kis212Tbl"), 4, 2);
        t->setColName(0, QStringLiteral("Beta"));
        t->setColName(1, QStringLiteral("TpC"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        const double rGas = 8.314462618;
        const double edTrueKj = 179.34;
        const double tpK[4] = { 520.0, 540.0, 560.0, 580.0 };
        for (int i = 0; i < 4; ++i) {
            const double beta =
                    (tpK[i] * tpK[i]) * std::exp(38.0 - (edTrueKj * 1000.0) / (rGas * tpK[i]));
            t->setCell(i, 0, beta);
            t->setCell(i, 1, tpK[i] - 273.15);
        }

        const QJsonObject kisResp = callRpc212(
                srv, QStringLiteral("curvemath.kissinger"),
                QJsonObject{ { QStringLiteral("table"), t->name() },
                             { QStringLiteral("rate_col"), QStringLiteral("Beta") },
                             { QStringLiteral("temp_col"), QStringLiteral("TpC") },
                             { QStringLiteral("temp_in_celsius"), true },
                             { QStringLiteral("top_axis_in_celsius"), true } });
        graphName = kisResp.value(QStringLiteral("result"))
                            .toObject()
                            .value(QStringLiteral("graph"))
                            .toString();
        CHECK212(!graphName.isEmpty(), "curvemath.kissinger failed: " << compact212(kisResp));
        if (graphName.isEmpty())
            return 1;

        if (MultiLayer *mlInit = findMultiLayer212(app.win, graphName)) {
            mlInit->showMaximized();
            pump212(20);
        }

        callRpc212(srv, QStringLiteral("graph.apply_style_preset"),
                   QJsonObject{ { QStringLiteral("graph"), graphName },
                                { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });
        if (MultiLayer *mlZoom = findMultiLayer212(app.win, graphName)) {
            mlZoom->setPageZoom(1.6);
            pump212(20);
        }
        callRpc212(
                srv, QStringLiteral("graph.set_title"),
                QJsonObject{
                        { QStringLiteral("graph"), graphName },
                        { QStringLiteral("title"),
                          QStringLiteral("熱脱離ピークのキッシンジャー解析\n(活性化エネルギーの算出)") } });
        callRpc212(srv, QStringLiteral("graph.auto_layout"),
                   QJsonObject{ { QStringLiteral("graph"), graphName } });

        MultiLayer *ml = findMultiLayer212(app.win, graphName);
        Graph *g0 = ml ? ml->layer(1) : nullptr;
        Plot *p0 = g0 ? g0->plotWidget() : nullptr;
        CHECK212(ml && g0 && p0 && p0->plotLayout(), "missing pre-save Kissinger MultiLayer");
        if (!ml || !g0 || !p0 || !p0->plotLayout())
            return 1;

        origSpacing = p0->plotLayout()->spacing();
        p0->updateLayout();
        origCanvasTop = p0->plotLayout()->canvasRect().top();
        CHECK212(origSpacing > 5, "expected raised plotLayout()->spacing(), got " << origSpacing);
        CHECK212(p0->property("_toriLinkedTopTitleSpacing").isValid(),
                 "expected _toriLinkedTopTitleSpacing on pre-save parent plot");

        const QJsonObject preInsp = callRpc212(
                srv, QStringLiteral("graph.inspect"),
                QJsonObject{ { QStringLiteral("graph"), graphName } });
        CHECK212(preInsp.value(QStringLiteral("result"))
                         .toObject()
                         .value(QStringLiteral("healthy"))
                         .toBool(),
                 "pre-save inspect unhealthy: " << compact212(preInsp));

        const QJsonObject saveResp = callRpc212(
                srv, QStringLiteral("app.save_project"),
                QJsonObject{ { QStringLiteral("path"), sciprjPath } });
        CHECK212(!saveResp.contains(QStringLiteral("error")),
                 "app.save_project failed: " << compact212(saveResp));

        // Export Zero-COM PPTX and extract embedded ToriGraphProject OLE stream
        ToriGraphPptx::DeckOptions opt;
        opt.perSlide = 1;
        opt.perGraphPresetScale = true;
        const ToriGraphPptx::DeckResult pptxRes =
                ToriGraphPptx::exportGraphs(app.win, QList<MyWidget *>() << ml, opt, pptxPath);
        CHECK212(pptxRes.ok && QFileInfo::exists(pptxPath),
                 "PptxExport failed: " << pptxRes.error.toStdString());

        torizip::ZipArchive zip;
        QString zipErr;
        CHECK212(zip.open(pptxPath, &zipErr), "ZipArchive open failed: " << zipErr.toStdString());
        const int oleIdx = zip.findEntry(QStringLiteral("ppt/embeddings/oleObject1.bin"));
        CHECK212(oleIdx >= 0, "oleObject1.bin missing in pptx");
        QByteArray oleBin;
        CHECK212(oleIdx >= 0 && zip.extract(oleIdx, oleBin, &zipErr),
                 "oleObject1.bin extract failed: " << zipErr.toStdString());

        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, SIZE_T(oleBin.size()));
        CHECK212(hg != nullptr, "GlobalAlloc failed");
        if (hg) {
            memcpy(GlobalLock(hg), oleBin.constData(), size_t(oleBin.size()));
            GlobalUnlock(hg);
            Microsoft::WRL::ComPtr<ILockBytes> lb;
            CHECK212(SUCCEEDED(CreateILockBytesOnHGlobal(hg, TRUE, &lb)),
                     "CreateILockBytesOnHGlobal failed");
            Microsoft::WRL::ComPtr<IStorage> stg;
            CHECK212(SUCCEEDED(StgOpenStorageOnILockBytes(lb.Get(), nullptr,
                                                          STGM_READ | STGM_SHARE_EXCLUSIVE,
                                                          nullptr, 0, &stg)),
                     "StgOpenStorageOnILockBytes failed");
            SciDAVisOle::OleGraphPayload payload;
            CHECK212(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg.Get(), &payload)),
                     "loadPayloadFromStorage failed");
            CHECK212(payload.projectBytes.contains("<ToriPlotLayout"),
                     "OLE ToriGraphProject missing <ToriPlotLayout");
            QFile fOle(oleSciprjPath);
            CHECK212(fOle.open(QIODevice::WriteOnly), "failed to write oleSciprjPath");
            if (fOle.isOpen()) {
                fOle.write(payload.projectBytes);
                fOle.close();
            }
        }
    }

    // Verify <ToriPlotLayout> was written to .sciprj and build a legacy copy stripped of it
    {
        QFile f(sciprjPath);
        CHECK212(f.open(QIODevice::ReadOnly), "failed to read saved .sciprj");
        const QString text = QString::fromUtf8(f.readAll());
        CHECK212(text.contains(QStringLiteral("<ToriPlotLayout spacing=\"%1\" linkedTopTitle=\"1\"/>")
                                       .arg(origSpacing)),
                 "saved .sciprj missing expected <ToriPlotLayout> tag");
        QString stripped = text;
        stripped.remove(QRegularExpression(QStringLiteral("<ToriPlotLayout[^\\n]*\\n")));
        QFile fLeg(legacySciprjPath);
        CHECK212(fLeg.open(QIODevice::WriteOnly), "failed to write legacy .sciprj");
        if (fLeg.isOpen()) {
            fLeg.write(stripped.toUtf8());
            fLeg.close();
        }
    }

    // 2. Reload .sciprj in fresh ApplicationWindow + test zoom change after reload
    {
        AppGuard212 app2(new ApplicationWindow());
        PythonAutomationServer srv2(app2.win);
        const QJsonObject openResp = callRpc212(
                srv2, QStringLiteral("app.open_project"),
                QJsonObject{ { QStringLiteral("path"), sciprjPath } });
        CHECK212(!openResp.contains(QStringLiteral("error")),
                 "app.open_project(.sciprj) failed: " << compact212(openResp));
        verifyReloadedKissinger212(srv2, app2.win, graphName,
                                   tmpDir.filePath(QStringLiteral("212_sciprj_reloaded.png")),
                                   origSpacing, origCanvasTop, "sciprj-reload");

        // Changing page zoom after reload must keep linked top-axis clear of GraphTitle
        if (MultiLayer *ml2 = findMultiLayer212(app2.win, graphName)) {
            ml2->setPageZoom(1.0);
            pump212(30);
            const QJsonObject lintZoom = callRpc212(
                    srv2, QStringLiteral("gui.layout_lint"),
                    QJsonObject{ { QStringLiteral("graph"), graphName } });
            CHECK212(lintZoom.value(QStringLiteral("result"))
                             .toObject()
                             .value(QStringLiteral("clean"))
                             .toBool(),
                     "post-reload zoom 1.0 layout_lint failed: " << compact212(lintZoom));
        }
    }

    // 3. Reload OLE ToriGraphProject in fresh ApplicationWindow
    {
        AppGuard212 app3(new ApplicationWindow());
        PythonAutomationServer srv3(app3.win);
        const QJsonObject openResp = callRpc212(
                srv3, QStringLiteral("app.open_project"),
                QJsonObject{ { QStringLiteral("path"), oleSciprjPath } });
        CHECK212(!openResp.contains(QStringLiteral("error")),
                 "app.open_project(OLE) failed: " << compact212(openResp));
        verifyReloadedKissinger212(srv3, app3.win, graphName,
                                   tmpDir.filePath(QStringLiteral("212_ole_reloaded.png")),
                                   origSpacing, origCanvasTop, "ole-reload");
    }

    // 4. Reload legacy .sciprj (without <ToriPlotLayout>) and verify syncChildOverlayAndInsetGeometries fallback
    {
        AppGuard212 app4(new ApplicationWindow());
        PythonAutomationServer srv4(app4.win);
        const QJsonObject openResp = callRpc212(
                srv4, QStringLiteral("app.open_project"),
                QJsonObject{ { QStringLiteral("path"), legacySciprjPath } });
        CHECK212(!openResp.contains(QStringLiteral("error")),
                 "app.open_project(legacy) failed: " << compact212(openResp));
        const QJsonObject insp = callRpc212(
                srv4, QStringLiteral("graph.inspect"),
                QJsonObject{ { QStringLiteral("graph"), graphName } });
        CHECK212(insp.value(QStringLiteral("result"))
                         .toObject()
                         .value(QStringLiteral("healthy"))
                         .toBool(),
                 "legacy-reload inspect unhealthy: " << compact212(insp));
        const QJsonObject lint = callRpc212(
                srv4, QStringLiteral("gui.layout_lint"),
                QJsonObject{ { QStringLiteral("graph"), graphName } });
        CHECK212(lint.value(QStringLiteral("result"))
                         .toObject()
                         .value(QStringLiteral("clean"))
                         .toBool(),
                 "legacy-reload layout_lint not clean: " << compact212(lint));
    }

    if (g212Failures == 0) {
        std::cout << "[PASS] Suite 212: All checks passed" << std::endl;
        return 0;
    }
    std::cerr << "[FAIL] Suite 212: " << g212Failures << " failure(s)" << std::endl;
    return 1;
}

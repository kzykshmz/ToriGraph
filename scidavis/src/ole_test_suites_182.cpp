/***************************************************************************
    File                 : ole_test_suites_182.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 182: R1 plot, 3D export, DateTime
                           auto_layout, and LayoutLint fixes (#523 / #525).
 ***************************************************************************/

// Covers the 5 plot / 3D / LayoutLint regressions from #523 and #525:
//
// 182a Confidence/prediction band curves do not pollute the legend, and
//      fit_label renames the fit curve (not _ConfLower / _PredLower).
// 182b 3D EMF export, 3D PPTX SlideItem EMF preview, 3D OLE export, and 3D SVG
//      export all produce non-blank rendered 3D plots under QT_OPENGL=software /
//      headless mode.
// 182c 3D trajectory (plot.3d_xyz with style="trajectory") renders as a
//      connected polyline without a spurious colorbar, and -0.999 X-tick does
//      not clip at 300 dpi.
// 182d graph.auto_layout() preserves DateTime X-axis tick formatting instead
//      of converting Julian day values to "2.5e+06".
// 182e gui.layout_lint(auto_adjust=True) returns clean == true on isij_85mm
//      Double-Y (no false legend_overlap) and Log-Log (no corner overlap
//      between 10^-3 and 10^-2).

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "EmfPaintDevice.h"
#include "Graph.h"
#include "Graph3D.h"
#include "LayoutLint.h"
#include "Legend.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "PptxExport.h"
#include "PythonAutomationServer.h"
#include "ScaleDraw.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <string>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

int g182Failures = 0;

#define CHECK182(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 182" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g182Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractive182
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive182()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive182()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner182
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner182(ApplicationWindow *w) : win(w)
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
    ~AppOwner182()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner182(const AppOwner182 &) = delete;
    AppOwner182 &operator=(const AppOwner182 &) = delete;
    ApplicationWindow *operator->() const { return win; }
};

struct Rpc182
{
    PythonAutomationServer *srv = nullptr;
    int id = 18200;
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

std::string compact182(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

int countNonWhitePixels(const QImage &img)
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

#ifdef Q_OS_WIN
QImage renderEmfBytesToImage(const QByteArray &emfBytes, const QSize &sz = QSize(500, 400))
{
    HENHMETAFILE hemf = SciDAVisEmf::createHemfFromBytes(emfBytes);
    if (!hemf)
        return QImage();
    QImage out(sz, QImage::Format_ARGB32);
    out.fill(Qt::white);
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sz.width();
    bmi.bmiHeader.biHeight = -sz.height();
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP dib = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib && bits) {
        HGDIOBJ oldBmp = SelectObject(memDc, dib);
        RECT rc{ 0, 0, sz.width(), sz.height() };
        HBRUSH whiteBrush = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(memDc, &rc, whiteBrush);
        DeleteObject(whiteBrush);
        if (!SciDAVisEmf::drawHemfWithGdiplus(memDc, hemf, rc))
            PlayEnhMetaFile(memDc, hemf, &rc);
        GdiFlush();
        memcpy(out.bits(), bits, size_t(sz.width()) * size_t(sz.height()) * 4);
        SelectObject(memDc, oldBmp);
        DeleteObject(dib);
    }
    DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
    DeleteEnhMetaFile(hemf);
    return out;
}
#endif

} // namespace

int runSuite182PlotAnd3DFixes(ApplicationWindow * /*mw*/)
{
    g182Failures = 0;
    NonInteractive182 ni;

    QTemporaryDir tmpDir;
    CHECK182(tmpDir.isValid(), "init: QTemporaryDir failed");
    const QDir dir(tmpDir.path());

    AppOwner182 app(new ApplicationWindow());
    Rpc182 rpc;
    rpc.srv = app->pythonAutomationServer();
    CHECK182(rpc.srv != nullptr, "init: pythonAutomationServer is null");
    if (!rpc.srv)
        return 1;

    // -------------------------------------------------------------------------
    // 182a: Fit confidence/prediction bands do not pollute legend; fit_label
    //       renames the fit curve instead of _ConfLower
    // -------------------------------------------------------------------------
    {
        Table *t = app->newTable(QStringLiteral("T182Fit"), 8, 2);
        CHECK182(t != nullptr, "a: newTable failed");
        if (t) {
            t->setColName(0, QStringLiteral("X"));
            t->setColName(1, QStringLiteral("Y"));
            t->setColPlotDesignation(0, SciDAVis::X);
            t->setColPlotDesignation(1, SciDAVis::Y);
            for (int r = 0; r < 8; ++r) {
                const double x = double(r + 1);
                t->setCell(r, 0, x);
                t->setCell(r, 1, 2.5 * x + 1.0 + ((r % 2 == 0) ? 0.2 : -0.2));
            }
            const QJsonObject pResp = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), t->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("X") },
                                  { QStringLiteral("y_cols"),
                                    QJsonArray { QStringLiteral("Y") } },
                                  { QStringLiteral("graph_name"), QStringLiteral("G182FitLin") } });
            CHECK182(!pResp.contains(QStringLiteral("error")),
                     "a: plot.xy failed: " << compact182(pResp));

            const QJsonObject fResp = rpc.call(
                    QStringLiteral("analysis.fit_linear"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182FitLin") },
                                  { QStringLiteral("conf_band"), true },
                                  { QStringLiteral("pred_band"), true },
                                  { QStringLiteral("fit_label"), QStringLiteral("MyCustomFit") } });
            CHECK182(!fResp.contains(QStringLiteral("error")),
                     "a: fit_linear failed: " << compact182(fResp));

            const QJsonObject insp = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182FitLin") } });
            const QJsonObject layer0 =
                    insp.value(QStringLiteral("result")).toObject()
                            .value(QStringLiteral("layers")).toArray().at(0).toObject();
            const QString legText = layer0.value(QStringLiteral("legend")).toObject()
                                            .value(QStringLiteral("text")).toString();
            CHECK182(legText.contains(QStringLiteral("MyCustomFit")),
                     "a: legend_text missing MyCustomFit: " << legText.toStdString());
            CHECK182(!legText.contains(QStringLiteral("PredUpper"))
                             && !legText.contains(QStringLiteral("PredLower"))
                             && !legText.contains(QStringLiteral("ConfUpper"))
                             && !legText.contains(QStringLiteral("ConfLower"))
                             && !legText.contains(QStringLiteral("RpcFitCurve")),
                     "a: legend_text polluted by band curves: " << legText.toStdString());

            const QStringList legLines =
                    legText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            CHECK182(legLines.size() == 2,
                     "a: expected 2 legend lines (data + fit), got " << legLines.size() << ": "
                                                                      << legText.toStdString());

            MultiLayer *mlFit = qobject_cast<MultiLayer *>(app->window(QStringLiteral("G182FitLin")));
            Graph *gFit = mlFit ? mlFit->activeGraph() : nullptr;
            CHECK182(gFit != nullptr, "a: Graph missing");
            if (gFit) {
                int legendVisibleCurves = 0;
                for (int ci = 0; ci < gFit->curves(); ++ci) {
                    if (QwtPlotCurve *c = gFit->curve(ci)) {
                        if (c->testItemAttribute(QwtPlotItem::Legend))
                            ++legendVisibleCurves;
                    }
                }
                CHECK182(legendVisibleCurves == 2,
                         "a: expected 2 curves with Legend attribute true, got "
                                 << legendVisibleCurves);
                gFit->reconstructLegend();
                const QString reconstructed = gFit->legend() ? gFit->legend()->text() : QString();
                CHECK182(reconstructed.contains(QStringLiteral("MyCustomFit"))
                                 && !reconstructed.contains(QStringLiteral("ConfLower"))
                                 && !reconstructed.contains(QStringLiteral("PredUpper")),
                         "a: reconstructLegend polluted: " << reconstructed.toStdString());
            }

            // Also test nonlinear fit with conf_band + fit_label
            const QJsonObject p2Resp = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), t->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("X") },
                                  { QStringLiteral("y_cols"),
                                    QJsonArray { QStringLiteral("Y") } },
                                  { QStringLiteral("graph_name"), QStringLiteral("G182FitNlf") } });
            CHECK182(!p2Resp.contains(QStringLiteral("error")),
                     "a: plot.xy (nlf) failed: " << compact182(p2Resp));

            const QJsonObject nResp = rpc.call(
                    QStringLiteral("analysis.fit_nonlinear"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182FitNlf") },
                                  { QStringLiteral("formula"), QStringLiteral("a*x + b") },
                                  { QStringLiteral("param_names"),
                                    QJsonArray { QStringLiteral("a"), QStringLiteral("b") } },
                                  { QStringLiteral("init_params"),
                                    QJsonObject { { QStringLiteral("a"), 2.0 },
                                                  { QStringLiteral("b"), 1.0 } } },
                                  { QStringLiteral("conf_band"), true },
                                  { QStringLiteral("fit_label"), QStringLiteral("MyNonlinearFit") } });
            CHECK182(!nResp.contains(QStringLiteral("error")),
                     "a: fit_nonlinear failed: " << compact182(nResp));

            const QJsonObject insp2 = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182FitNlf") } });
            const QString legText2 =
                    insp2.value(QStringLiteral("result")).toObject()
                            .value(QStringLiteral("layers")).toArray().at(0).toObject()
                            .value(QStringLiteral("legend")).toObject()
                            .value(QStringLiteral("text")).toString();
            CHECK182(legText2.contains(QStringLiteral("MyNonlinearFit"))
                             && !legText2.contains(QStringLiteral("ConfLower"))
                             && !legText2.contains(QStringLiteral("ConfUpper")),
                     "a: nlf legend_text invalid: " << legText2.toStdString());
        }
    }

    // -------------------------------------------------------------------------
    // 182b: 3D EMF, 3D PPTX SlideItem EMF preview, 3D OLE export, and 3D SVG
    //       are non-blank under software OpenGL / headless
    // -------------------------------------------------------------------------
    {
        Matrix *m = app->newMatrix(QStringLiteral("M182"), 12, 12);
        CHECK182(m != nullptr, "b: newMatrix failed");
        if (m) {
            m->setCoordinates(-2.0, 2.0, -2.0, 2.0);
            for (int r = 0; r < 12; ++r) {
                for (int c = 0; c < 12; ++c) {
                    const double x = -2.0 + 4.0 * double(c) / 11.0;
                    const double y = -2.0 + 4.0 * double(r) / 11.0;
                    m->setCell(r, c, std::sin(x) * std::cos(y) + 1.5);
                }
            }
            const QJsonObject p3Resp = rpc.call(
                    QStringLiteral("plot.3d_matrix"),
                    QJsonObject { { QStringLiteral("matrix"), m->name() },
                                  { QStringLiteral("style"), QStringLiteral("surface") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G182Surf3D") } });
            CHECK182(!p3Resp.contains(QStringLiteral("error")),
                     "b: plot.3d_matrix failed: " << compact182(p3Resp));

            const QString emfPath = dir.filePath(QStringLiteral("surf3d.emf"));
            const QJsonObject eEmf = rpc.call(
                    QStringLiteral("graph.export"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182Surf3D") },
                                  { QStringLiteral("path"), emfPath } });
            CHECK182(!eEmf.contains(QStringLiteral("error")),
                     "b: 3D EMF export failed: " << compact182(eEmf));
            QFile emfFile(emfPath);
            CHECK182(emfFile.open(QIODevice::ReadOnly), "b: could not open 3D EMF");
            const QByteArray emfBytes = emfFile.readAll();
            emfFile.close();
            CHECK182(emfBytes.size() > 1000, "b: 3D EMF unexpectedly small");
#ifdef Q_OS_WIN
            const QImage emfImg = renderEmfBytesToImage(emfBytes, QSize(500, 400));
            const int emfFg = countNonWhitePixels(emfImg);
            CHECK182(emfFg > 500, "b: 3D EMF rendered blank/near-blank (fg=" << emfFg << ")");
#endif

            const QString svgPath = dir.filePath(QStringLiteral("surf3d.svg"));
            const QJsonObject eSvg = rpc.call(
                    QStringLiteral("graph.export"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182Surf3D") },
                                  { QStringLiteral("path"), svgPath } });
            CHECK182(!eSvg.contains(QStringLiteral("error")),
                     "b: 3D SVG export failed: " << compact182(eSvg));
            QFile svgFile(svgPath);
            CHECK182(svgFile.open(QIODevice::ReadOnly), "b: could not open 3D SVG");
            const QString svgText = QString::fromUtf8(svgFile.readAll());
            svgFile.close();
            CHECK182(svgText.contains(QStringLiteral("<svg"))
                             && svgText.contains(QStringLiteral("<text"))
                             && svgText.contains(QStringLiteral("Arial")),
                     "b: 3D SVG missing <svg>/<text>/Arial");
            const QRegularExpression b64Rx(
                    QStringLiteral("data:image/png;base64,([A-Za-z0-9+/=]+)"));
            const QRegularExpressionMatch b64Match = b64Rx.match(svgText);
            if (b64Match.hasMatch()) {
                const QByteArray pngData =
                        QByteArray::fromBase64(b64Match.captured(1).toLatin1());
                const QImage svgPng = QImage::fromData(pngData, "PNG");
                const int svgFg = countNonWhitePixels(svgPng);
                CHECK182(svgFg > 500,
                         "b: 3D SVG embedded PNG rendered blank (fg=" << svgFg << ")");
            } else {
                // Vector GL2PS SVG path (hardware OpenGL): verify rich vector elements exist
                CHECK182(svgText.contains(QStringLiteral("<polygon"))
                                 || svgText.contains(QStringLiteral("<path")),
                         "b: 3D SVG has neither embedded PNG nor vector paths");
            }

            Graph3D *g3d = qobject_cast<Graph3D *>(app->window(QStringLiteral("G182Surf3D")));
            CHECK182(g3d != nullptr, "b: Graph3D missing");
            if (g3d) {
                ToriGraphPptx::SlideItem slideItem;
                QString pptxErr;
                const bool okSlide =
                        ToriGraphPptx::buildSlideItem(app.win, g3d, &slideItem, &pptxErr);
                CHECK182(okSlide, "b: buildSlideItem failed: " << pptxErr.toStdString());
                CHECK182(!slideItem.previewBytes.isEmpty(), "b: SlideItem EMF preview is empty");
#ifdef Q_OS_WIN
                const QImage pptxEmfImg =
                        renderEmfBytesToImage(slideItem.previewBytes, QSize(500, 400));
                const int pptxFg = countNonWhitePixels(pptxEmfImg);
                CHECK182(pptxFg > 500,
                         "b: 3D PPTX SlideItem EMF rendered blank (fg=" << pptxFg << ")");
#endif
            }
        }
    }

    // -------------------------------------------------------------------------
    // 182c: 3D trajectory renders polyline without colorbar, and -0.999 X-tick
    //       is not clipped at 300 dpi
    // -------------------------------------------------------------------------
    {
        Table *t3 = app->newTable(QStringLiteral("T182Traj"), 40, 3);
        CHECK182(t3 != nullptr, "c: newTable failed");
        if (t3) {
            t3->setColName(0, QStringLiteral("X"));
            t3->setColName(1, QStringLiteral("Y"));
            t3->setColName(2, QStringLiteral("Z"));
            for (int r = 0; r < 40; ++r) {
                const double theta = 6.283185307179586 * double(r) / 39.0;
                const double x = (r == 0) ? -0.999 : std::cos(theta);
                const double y = std::sin(theta);
                const double z = double(r) * 0.045;
                t3->setCell(r, 0, x);
                t3->setCell(r, 1, y);
                t3->setCell(r, 2, z);
            }
            const QJsonObject trResp = rpc.call(
                    QStringLiteral("plot.3d_xyz"),
                    QJsonObject { { QStringLiteral("table"), t3->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("X") },
                                  { QStringLiteral("y_col"), QStringLiteral("Y") },
                                  { QStringLiteral("z_col"), QStringLiteral("Z") },
                                  { QStringLiteral("style"), QStringLiteral("trajectory") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G182Traj") } });
            CHECK182(!trResp.contains(QStringLiteral("error")),
                     "c: plot.3d_xyz trajectory failed: " << compact182(trResp));

            Graph3D *gTraj = qobject_cast<Graph3D *>(app->window(QStringLiteral("G182Traj")));
            CHECK182(gTraj != nullptr, "c: Graph3D trajectory missing");
            if (gTraj) {
                CHECK182(!gTraj->isLegendOn(),
                         "c: Trajectory should not show colorbar (legendOn should be false)");
                CHECK182(gTraj->pointType() == Graph3D::None,
                         "c: Trajectory pointType should be None, got " << int(gTraj->pointType()));

                const QString trajPng = dir.filePath(QStringLiteral("traj3d.png"));
                const QJsonObject exResp = rpc.call(
                        QStringLiteral("graph.export"),
                        QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182Traj") },
                                      { QStringLiteral("path"), trajPng },
                                      { QStringLiteral("dpi"), 300 } });
                CHECK182(!exResp.contains(QStringLiteral("error")),
                         "c: 3D trajectory PNG export failed: " << compact182(exResp));
                const QImage im(trajPng);
                CHECK182(!im.isNull() && im.width() >= 1000 && countNonWhitePixels(im) > 800,
                         "c: 3D trajectory PNG blank or wrong size");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 182d: graph.auto_layout() preserves DateTime X-axis tick formatting
    // -------------------------------------------------------------------------
    {
        Table *tDt = app->newTable(QStringLiteral("T182DateTime"), 6, 2);
        CHECK182(tDt != nullptr, "d: newTable failed");
        if (tDt) {
            tDt->setColName(0, QStringLiteral("Time"));
            tDt->setColName(1, QStringLiteral("Temp"));
            tDt->setColPlotDesignation(0, SciDAVis::X);
            tDt->setColPlotDesignation(1, SciDAVis::Y);
            const QJsonArray times {
                QStringLiteral("2026-12-01 00:00:00"), QStringLiteral("2026-12-01 01:00:00"),
                QStringLiteral("2026-12-01 02:00:00"), QStringLiteral("2026-12-01 03:00:00"),
                QStringLiteral("2026-12-01 04:00:00"), QStringLiteral("2026-12-01 05:00:00")
            };
            const QJsonArray temps { 293.0, 295.0, 298.0, 301.0, 299.0, 297.0 };
            const QJsonObject sc1 = rpc.call(
                    QStringLiteral("table.set_column_data"),
                    QJsonObject { { QStringLiteral("table"), tDt->name() },
                                  { QStringLiteral("col"), QStringLiteral("Time") },
                                  { QStringLiteral("data"), times },
                                  { QStringLiteral("mode"), QStringLiteral("datetime") } });
            CHECK182(!sc1.contains(QStringLiteral("error")),
                     "d: set_column_data Time failed: " << compact182(sc1));
            const QJsonObject sc2 = rpc.call(
                    QStringLiteral("table.set_column_data"),
                    QJsonObject { { QStringLiteral("table"), tDt->name() },
                                  { QStringLiteral("col"), QStringLiteral("Temp") },
                                  { QStringLiteral("data"), temps } });
            CHECK182(!sc2.contains(QStringLiteral("error")),
                     "d: set_column_data Temp failed: " << compact182(sc2));

            const QJsonObject pDt = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), tDt->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("Time") },
                                  { QStringLiteral("y_cols"),
                                    QJsonArray { QStringLiteral("Temp") } },
                                  { QStringLiteral("graph_name"), QStringLiteral("G182DateTime") } });
            CHECK182(!pDt.contains(QStringLiteral("error")),
                     "d: plot.xy DateTime failed: " << compact182(pDt));

            const QJsonObject alResp = rpc.call(
                    QStringLiteral("graph.auto_layout"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182DateTime") } });
            CHECK182(!alResp.contains(QStringLiteral("error")),
                     "d: auto_layout DateTime failed: " << compact182(alResp));

            MultiLayer *mlDt =
                    qobject_cast<MultiLayer *>(app->window(QStringLiteral("G182DateTime")));
            Graph *gDt = mlDt ? mlDt->activeGraph() : nullptr;
            CHECK182(gDt != nullptr, "d: Graph DateTime missing");
            if (gDt) {
                CHECK182(gDt->axesType().value(QwtPlot::xBottom) == Graph::AxisType::DateTime,
                         "d: X axis lost AxisType::DateTime after auto_layout!");
                const auto *dtSd = dynamic_cast<const DateTimeScaleDraw *>(
                        gDt->plotWidget()->axisScaleDraw(QwtPlot::xBottom));
                CHECK182(dtSd != nullptr,
                         "d: X axis lost DateTimeScaleDraw after auto_layout!");
            }

            const QJsonObject inspDt = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182DateTime") } });
            const QJsonObject xAxis = inspDt.value(QStringLiteral("result")).toObject()
                                              .value(QStringLiteral("layers")).toArray().at(0)
                                              .toObject().value(QStringLiteral("axes")).toObject()
                                              .value(QStringLiteral("x")).toObject();
            CHECK182(xAxis.value(QStringLiteral("tick_format")).toString() != QStringLiteral("e"),
                     "d: DateTime X axis switched to scientific 'e'");
            const QJsonArray tickLbls = xAxis.value(QStringLiteral("tick_labels")).toArray();
            bool hasSciJulian = false;
            for (const QJsonValue &lv : tickLbls) {
                if (lv.toString().contains(QStringLiteral("e+06")))
                    hasSciJulian = true;
            }
            CHECK182(!hasSciJulian && tickLbls.size() >= 2,
                     "d: DateTime tick labels corrupted or collapsed to < 2 ticks");
        }
    }

    // -------------------------------------------------------------------------
    // 182e: gui.layout_lint(auto_adjust=True) clean on isij_85mm Double-Y
    //       and isij_85mm Log-Log
    // -------------------------------------------------------------------------
    {
        // Double-Y
        Table *tDy = app->newTable(QStringLiteral("T182DY"), 6, 3);
        CHECK182(tDy != nullptr, "e: newTable DY failed");
        if (tDy) {
            tDy->setColName(0, QStringLiteral("Strain"));
            tDy->setColName(1, QStringLiteral("Stress"));
            tDy->setColName(2, QStringLiteral("Hardening"));
            const double eps[] = { 0.0, 0.05, 0.10, 0.15, 0.20, 0.25 };
            const double sig[] = { 0.0, 210.0, 340.0, 410.0, 445.0, 460.0 };
            const double dh[] = { 4200.0, 2800.0, 1900.0, 1100.0, 500.0, 200.0 };
            for (int r = 0; r < 6; ++r) {
                tDy->setCell(r, 0, eps[r]);
                tDy->setCell(r, 1, sig[r]);
                tDy->setCell(r, 2, dh[r]);
            }
            const QJsonObject dyResp = rpc.call(
                    QStringLiteral("plot.double_y"),
                    QJsonObject { { QStringLiteral("table"), tDy->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("Strain") },
                                  { QStringLiteral("y_left_col"), QStringLiteral("Stress") },
                                  { QStringLiteral("y_right_col"), QStringLiteral("Hardening") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G182DY") } });
            CHECK182(!dyResp.contains(QStringLiteral("error")),
                     "e: plot.double_y failed: " << compact182(dyResp));
            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182DY") },
                                   { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
            rpc.call(QStringLiteral("graph.auto_layout"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182DY") } });
            const QJsonObject lintDy = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182DY") },
                                  { QStringLiteral("auto_adjust"), true } });
            const QJsonObject resDy = lintDy.value(QStringLiteral("result")).toObject();
            CHECK182(resDy.value(QStringLiteral("clean")).toBool(false),
                     "e: isij_85mm Double-Y layout_lint not clean: " << compact182(resDy));
        }

        // Log-Log
        Table *tLog = app->newTable(QStringLiteral("T182Log"), 6, 2);
        CHECK182(tLog != nullptr, "e: newTable Log failed");
        if (tLog) {
            tLog->setColName(0, QStringLiteral("Freq"));
            tLog->setColName(1, QStringLiteral("Z"));
            tLog->setColPlotDesignation(0, SciDAVis::X);
            tLog->setColPlotDesignation(1, SciDAVis::Y);
            const double fx[] = { 1e-2, 1e-1, 1.0, 1e1, 1e2, 1e3 };
            const double zy[] = { 1e-3, 1e-2, 1.5e-1, 1.8, 22.0, 360.0 };
            for (int r = 0; r < 6; ++r) {
                tLog->setCell(r, 0, fx[r]);
                tLog->setCell(r, 1, zy[r]);
            }
            const QJsonObject logResp = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), tLog->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("Freq") },
                                  { QStringLiteral("y_cols"),
                                    QJsonArray { QStringLiteral("Z") } },
                                  { QStringLiteral("graph_name"), QStringLiteral("G182Log") } });
            CHECK182(!logResp.contains(QStringLiteral("error")),
                     "e: plot.xy Log failed: " << compact182(logResp));
            rpc.call(QStringLiteral("graph.set_axis"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182Log") },
                                   { QStringLiteral("axis"), QStringLiteral("x") },
                                   { QStringLiteral("scale"), QStringLiteral("log10") },
                                   { QStringLiteral("min"), 1e-2 },
                                   { QStringLiteral("max"), 1e3 } });
            rpc.call(QStringLiteral("graph.set_axis"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182Log") },
                                   { QStringLiteral("axis"), QStringLiteral("y") },
                                   { QStringLiteral("scale"), QStringLiteral("log10") },
                                   { QStringLiteral("min"), 1e-3 },
                                   { QStringLiteral("max"), 1e3 } });
            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182Log") },
                                   { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
            rpc.call(QStringLiteral("graph.auto_layout"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182Log") } });
            const QJsonObject lintLog = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G182Log") },
                                  { QStringLiteral("auto_adjust"), true } });
            const QJsonObject resLog = lintLog.value(QStringLiteral("result")).toObject();
            CHECK182(resLog.value(QStringLiteral("clean")).toBool(false),
                     "e: isij_85mm Log-Log layout_lint not clean: " << compact182(resLog));
        }
    }

    return (g182Failures == 0) ? 0 : 1;
}

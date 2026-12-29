/***************************************************************************
    File                 : ole_test_suites_192.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 192: Graph3D fallback/vector
                           framing, non-clipping across 3D Trajectory /
                           Surface / Bars / Function, and Z-min bar clearance.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "EmfPaintDevice.h"
#include "Graph.h"
#include "Graph3D.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <string>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

int g192Failures = 0;

#define CHECK192(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 192" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g192Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractive192
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive192()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive192()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner192
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner192(ApplicationWindow *w) : win(w)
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
    ~AppOwner192()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner192(const AppOwner192 &) = delete;
    AppOwner192 &operator=(const AppOwner192 &) = delete;
    ApplicationWindow *operator->() const { return win; }
};

struct Rpc192
{
    PythonAutomationServer *srv = nullptr;
    int id = 19200;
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

std::string compact192(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

struct ImageBounds192
{
    int fgCount = 0;
    int minX = -1;
    int maxX = -1;
    int minY = -1;
    int maxY = -1;
};

ImageBounds192 measureForegroundBounds192(const QImage &img)
{
    ImageBounds192 b;
    if (img.isNull() || img.width() <= 0 || img.height() <= 0)
        return b;
    const QImage rgba = img.convertToFormat(QImage::Format_ARGB32);
    b.minX = rgba.width();
    b.minY = rgba.height();
    for (int y = 0; y < rgba.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(rgba.constScanLine(y));
        for (int x = 0; x < rgba.width(); ++x) {
            const QRgb px = line[x];
            if (qAlpha(px) > 16 && (qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245)) {
                ++b.fgCount;
                if (x < b.minX)
                    b.minX = x;
                if (x > b.maxX)
                    b.maxX = x;
                if (y < b.minY)
                    b.minY = y;
                if (y > b.maxY)
                    b.maxY = y;
            }
        }
    }
    return b;
}

#ifdef Q_OS_WIN
QImage renderEmfBytesToImage192(const QByteArray &emfBytes, const QSize &sz = QSize(600, 480))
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

void verify3DExportsUnclipped(Rpc192 &rpc, const QDir &dir, const QString &graphName,
                              const QString &tag, int minMarginPx)
{
    const QString pngPath = dir.filePath(tag + QStringLiteral(".png"));
    const QString pdfPath = dir.filePath(tag + QStringLiteral(".pdf"));
    const QString svgPath = dir.filePath(tag + QStringLiteral(".svg"));
    const QString emfPath = dir.filePath(tag + QStringLiteral(".emf"));

    const QJsonObject rPng = rpc.call(QStringLiteral("graph.export"),
                                      QJsonObject{ { QStringLiteral("graph"), graphName },
                                                   { QStringLiteral("path"), pngPath },
                                                   { QStringLiteral("dpi"), 300 } });
    CHECK192(!rPng.contains(QStringLiteral("error")),
             "[" << tag.toStdString() << "] PNG export failed: " << compact192(rPng));
    const QImage imPng(pngPath);
    const ImageBounds192 pb = measureForegroundBounds192(imPng);
    CHECK192(!imPng.isNull() && pb.fgCount > 800,
             "[" << tag.toStdString() << "] PNG blank or missing (fg=" << pb.fgCount << ")");
    if (!imPng.isNull() && pb.fgCount > 0) {
        const int leftGap = pb.minX;
        const int rightGap = imPng.width() - 1 - pb.maxX;
        const int topGap = pb.minY;
        const int botGap = imPng.height() - 1 - pb.maxY;
        std::cout << "[INFO] 192 " << tag.toStdString() << " PNG " << imPng.width() << "x"
                  << imPng.height() << " margins L=" << leftGap << " R=" << rightGap
                  << " T=" << topGap << " B=" << botGap << "\n";
        CHECK192(leftGap >= minMarginPx && rightGap >= minMarginPx && topGap >= minMarginPx
                         && botGap >= minMarginPx,
                 "[" << tag.toStdString() << "] PNG clipped at edge (L=" << leftGap
                     << " R=" << rightGap << " T=" << topGap << " B=" << botGap << ")");
    }

    const QJsonObject rPdf = rpc.call(QStringLiteral("graph.export"),
                                      QJsonObject{ { QStringLiteral("graph"), graphName },
                                                   { QStringLiteral("path"), pdfPath } });
    CHECK192(!rPdf.contains(QStringLiteral("error")),
             "[" << tag.toStdString() << "] PDF export failed: " << compact192(rPdf));
    QFile fPdf(pdfPath);
    CHECK192(fPdf.open(QIODevice::ReadOnly) && fPdf.read(5) == "%PDF-" && fPdf.size() > 1024,
             "[" << tag.toStdString() << "] PDF invalid or too small");

    const QJsonObject rSvg = rpc.call(QStringLiteral("graph.export"),
                                      QJsonObject{ { QStringLiteral("graph"), graphName },
                                                   { QStringLiteral("path"), svgPath } });
    CHECK192(!rSvg.contains(QStringLiteral("error")),
             "[" << tag.toStdString() << "] SVG export failed: " << compact192(rSvg));
    QFile fSvg(svgPath);
    CHECK192(fSvg.open(QIODevice::ReadOnly), "[" << tag.toStdString() << "] SVG open failed");
    const QString svgText = QString::fromUtf8(fSvg.readAll());
    CHECK192(svgText.contains(QStringLiteral("<svg")) && svgText.contains(QStringLiteral("<text")),
             "[" << tag.toStdString() << "] SVG missing <svg> or <text>");
    const QRegularExpression b64Rx(
            QStringLiteral("data:image/png;base64,([A-Za-z0-9+/=]+)"));
    const QRegularExpressionMatch b64Match = b64Rx.match(svgText);
    if (b64Match.hasMatch()) {
        const QImage svgPng = QImage::fromData(
                QByteArray::fromBase64(b64Match.captured(1).toLatin1()), "PNG");
        const ImageBounds192 sb = measureForegroundBounds192(svgPng);
        CHECK192(!svgPng.isNull() && sb.fgCount > 500,
                 "[" << tag.toStdString() << "] SVG embedded PNG blank");
        if (!svgPng.isNull() && sb.fgCount > 0) {
            CHECK192(sb.minX >= 2 && (svgPng.width() - 1 - sb.maxX) >= 2 && sb.minY >= 2
                             && (svgPng.height() - 1 - sb.maxY) >= 2,
                     "[" << tag.toStdString() << "] SVG embedded PNG clipped at edge (L="
                         << sb.minX << " R=" << (svgPng.width() - 1 - sb.maxX)
                         << " T=" << sb.minY << " B=" << (svgPng.height() - 1 - sb.maxY) << ")");
        }
    }

    const QJsonObject rEmf = rpc.call(QStringLiteral("graph.export"),
                                      QJsonObject{ { QStringLiteral("graph"), graphName },
                                                   { QStringLiteral("path"), emfPath } });
    CHECK192(!rEmf.contains(QStringLiteral("error")),
             "[" << tag.toStdString() << "] EMF export failed: " << compact192(rEmf));
    QFile fEmf(emfPath);
    CHECK192(fEmf.open(QIODevice::ReadOnly), "[" << tag.toStdString() << "] EMF open failed");
    const QByteArray emfBytes = fEmf.readAll();
    CHECK192(emfBytes.size() > 1000, "[" << tag.toStdString() << "] EMF too small");
#ifdef Q_OS_WIN
    const QImage imEmf = renderEmfBytesToImage192(emfBytes, QSize(600, 480));
    const ImageBounds192 eb = measureForegroundBounds192(imEmf);
    CHECK192(!imEmf.isNull() && eb.fgCount > 500,
             "[" << tag.toStdString() << "] EMF rendered blank (fg=" << eb.fgCount << ")");
    if (!imEmf.isNull() && eb.fgCount > 0) {
        CHECK192(eb.minX >= 2 && (imEmf.width() - 1 - eb.maxX) >= 2 && eb.minY >= 2
                         && (imEmf.height() - 1 - eb.maxY) >= 2,
                 "[" << tag.toStdString() << "] EMF clipped at edge (L=" << eb.minX
                     << " R=" << (imEmf.width() - 1 - eb.maxX) << " T=" << eb.minY
                     << " B=" << (imEmf.height() - 1 - eb.maxY) << ")");
    }
#endif
}

} // namespace

int runSuite192Graph3DFramingAndExport(ApplicationWindow * /*mw*/)
{
    g192Failures = 0;
    NonInteractive192 ni;
    QTemporaryDir tmpDir;
    CHECK192(tmpDir.isValid(), "init: QTemporaryDir failed");
    const QDir dir(tmpDir.path());

    AppOwner192 app(new ApplicationWindow());
    Rpc192 rpc;
    rpc.srv = app->pythonAutomationServer();
    CHECK192(rpc.srv != nullptr, "init: pythonAutomationServer is null");
    if (!rpc.srv)
        return 1;

    // -------------------------------------------------------------------------
    // 192e: Layer PDF export parity at 100% vs 200% zoom with CJK + isij_85mm
    // -------------------------------------------------------------------------
    {
        Table *tPdf = app->newTable(QStringLiteral("T192_PdfZoom"), 8, 2);
        CHECK192(tPdf != nullptr, "e: newTable failed");
        if (tPdf) {
            tPdf->setColName(0, QStringLiteral("x"));
            tPdf->setColName(1, QStringLiteral("y1"));
            for (int r = 0; r < 8; ++r) {
                tPdf->setCell(r, 0, r + 1.0);
                tPdf->setCell(r, 1, (r + 1.0) * 2.0);
            }
            MultiLayer *mlPdf = app->multilayerPlot(
                    tPdf, QStringList() << QStringLiteral("T192_PdfZoom_y1"), Graph::LineSymbols);
            CHECK192(mlPdf && mlPdf->activeGraph(), "e: multilayerPlot failed");
            if (mlPdf && mlPdf->activeGraph()) {
                mlPdf->applyStylePresetById(QStringLiteral("isij_85mm"));
                Graph *gPdf = mlPdf->activeGraph();
                gPdf->setAxisTitle(QwtPlot::yLeft, QStringLiteral("Intensity / a.u. (強度)"));
                const QString p100 = dir.filePath(QStringLiteral("isij_100.pdf"));
                const QString p200 = dir.filePath(QStringLiteral("isij_200.pdf"));
                mlPdf->setPageZoom(1.0);
                QApplication::processEvents();
                gPdf->exportVector(p100);
                mlPdf->setPageZoom(2.0);
                QApplication::processEvents();
                gPdf->exportVector(p200);
                const qint64 sz1 = QFileInfo(p100).size();
                const qint64 sz2 = QFileInfo(p200).size();
                CHECK192(sz1 > 1000 && qAbs(sz2 - sz1) <= qMax<qint64>(64, sz1 / 100),
                         "e: isij_85mm CJK layer PDF at 200% differs from 100%: " << sz1 << " vs "
                                                                                   << sz2);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 192a: Default 3D Trajectory framing across z_rotation = 15, 30, 45
    // -------------------------------------------------------------------------
    {
        Table *tTraj = app->newTable(QStringLiteral("T192_Traj"), 60, 3);
        CHECK192(tTraj != nullptr, "a: newTable failed");
        if (tTraj) {
            tTraj->setColName(0, QStringLiteral("X"));
            tTraj->setColName(1, QStringLiteral("Y"));
            tTraj->setColName(2, QStringLiteral("Z"));
            for (int r = 0; r < 60; ++r) {
                const double t = 4.0 * 3.14159265358979323846 * double(r) / 59.0;
                const double rad = 0.8 + 2.3 * double(r) / 59.0;
                tTraj->setCell(r, 0, rad * std::cos(t));
                tTraj->setCell(r, 1, rad * std::sin(t));
                tTraj->setCell(r, 2, double(r) * 0.2);
            }
            const QJsonObject pResp = rpc.call(
                    QStringLiteral("plot.3d_xyz"),
                    QJsonObject{ { QStringLiteral("table"), tTraj->name() },
                                 { QStringLiteral("x_col"), QStringLiteral("X") },
                                 { QStringLiteral("y_col"), QStringLiteral("Y") },
                                 { QStringLiteral("z_col"), QStringLiteral("Z") },
                                 { QStringLiteral("style"), QStringLiteral("trajectory") },
                                 { QStringLiteral("graph_name"), QStringLiteral("G192Traj") } });
            CHECK192(!pResp.contains(QStringLiteral("error")),
                     "a: plot.3d_xyz failed: " << compact192(pResp));

            Graph3D *g3d = qobject_cast<Graph3D *>(app->window(QStringLiteral("G192Traj")));
            CHECK192(g3d != nullptr, "a: Graph3D missing");
            if (g3d) {
                g3d->setTitle(QStringLiteral("3D Trajectory Default"), Qt::black, g3d->titleFont());
                verify3DExportsUnclipped(rpc, dir, QStringLiteral("G192Traj"),
                                         QStringLiteral("traj_default_z15"), 6);
                g3d->setRotation(30.0, 0.0, 38.0);
                verify3DExportsUnclipped(rpc, dir, QStringLiteral("G192Traj"),
                                         QStringLiteral("traj_z38"), 6);
                g3d->setRotation(30.0, 0.0, 45.0);
                verify3DExportsUnclipped(rpc, dir, QStringLiteral("G192Traj"),
                                         QStringLiteral("traj_z45"), 6);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 192b & 192c: 3D Surface and 3D Bars (z_rotation=40) unclipped + Bars Z-min
    // -------------------------------------------------------------------------
    {
        Matrix *mSurf = app->newMatrix(QStringLiteral("M192_Surf"), 24, 24);
        CHECK192(mSurf != nullptr, "b: newMatrix Surf failed");
        if (mSurf) {
            mSurf->setCoordinates(-3.0, 3.0, -3.0, 3.0);
            for (int r = 0; r < 24; ++r) {
                for (int c = 0; c < 24; ++c) {
                    const double x = -3.0 + 6.0 * double(c) / 23.0;
                    const double y = -3.0 + 6.0 * double(r) / 23.0;
                    mSurf->setCell(r, c, std::sin(x) * std::cos(y) + 0.35 * std::exp(-0.3 * (x * x + y * y)));
                }
            }
            const QJsonObject ps = rpc.call(
                    QStringLiteral("plot.3d_matrix"),
                    QJsonObject{ { QStringLiteral("matrix"), mSurf->name() },
                                 { QStringLiteral("style"), QStringLiteral("surface") },
                                 { QStringLiteral("graph_name"), QStringLiteral("G192Surf") } });
            CHECK192(!ps.contains(QStringLiteral("error")),
                     "b: plot.3d_matrix surface failed: " << compact192(ps));
            if (auto *g3s = qobject_cast<Graph3D *>(app->window(QStringLiteral("G192Surf")))) {
                g3s->setTitle(QStringLiteral("3D Surface"), Qt::black, g3s->titleFont());
                g3s->setAxesLabels(QStringList{ QStringLiteral("X (mm)"), QStringLiteral("Y (mm)"),
                                                QStringLiteral("Z (a.u.)") });
                g3s->setRotation(30.0, 0.0, 40.0);
                verify3DExportsUnclipped(rpc, dir, QStringLiteral("G192Surf"),
                                         QStringLiteral("surf_z40"), 6);
            }
        }

        Matrix *mBars = app->newMatrix(QStringLiteral("M192_Bars"), 8, 8);
        CHECK192(mBars != nullptr, "c: newMatrix Bars failed");
        if (mBars) {
            mBars->setCoordinates(1.0, 8.0, 1.0, 8.0);
            for (int r = 0; r < 8; ++r) {
                for (int c = 0; c < 8; ++c) {
                    // Put a tall bar at the leftmost corner (xLo=1, yHi=8) so Z-min clearance is stressed
                    const double val = (c == 0 && r == 7) ? 4.5
                            : (1.0 + 10.0 * std::abs(std::sin(0.5 * (r + 1)) * std::cos(0.4 * (c + 1))));
                    mBars->setCell(r, c, val);
                }
            }
            const QJsonObject pb = rpc.call(
                    QStringLiteral("plot.3d_matrix"),
                    QJsonObject{ { QStringLiteral("matrix"), mBars->name() },
                                 { QStringLiteral("style"), QStringLiteral("bars") },
                                 { QStringLiteral("graph_name"), QStringLiteral("G192Bars") } });
            CHECK192(!pb.contains(QStringLiteral("error")),
                     "c: plot.3d_matrix bars failed: " << compact192(pb));
            if (auto *g3b = qobject_cast<Graph3D *>(app->window(QStringLiteral("G192Bars")))) {
                g3b->setTitle(QStringLiteral("3D Bars"), Qt::black, g3b->titleFont());
                g3b->setAxesLabels(QStringList{ QStringLiteral("Row"), QStringLiteral("Col"),
                                                QStringLiteral("Height") });
                g3b->setRotation(30.0, 0.0, 40.0);
                // The range of the data: bars have 0 on their axis by themselves, which is a
                // shorter label and another colour of the leftmost bar.
                double zMin = mBars->cell(0, 0), zMax = zMin;
                for (int r = 0; r < 8; ++r) {
                    for (int c = 0; c < 8; ++c) {
                        zMin = qMin(zMin, mBars->cell(r, c));
                        zMax = qMax(zMax, mBars->cell(r, c));
                    }
                }
                const QJsonObject range = rpc.call(
                        QStringLiteral("graph.set_3d_options"),
                        QJsonObject{ { QStringLiteral("graph"), QStringLiteral("G192Bars") },
                                     { QStringLiteral("z_range"), QJsonArray{ zMin, zMax } } });
                CHECK192(!range.contains(QStringLiteral("error")),
                         "c: z_range failed: " << compact192(range));
                verify3DExportsUnclipped(rpc, dir, QStringLiteral("G192Bars"),
                                         QStringLiteral("bars_z40"), 6);

                // Verify Z-min tick label ("1.041") clears the leftmost colored bar with a white gap
                const QImage imBars(dir.filePath(QStringLiteral("bars_z40.png")));
                CHECK192(!imBars.isNull(), "c: bars_z40.png missing");
                if (!imBars.isNull()) {
                    const QImage rgba = imBars.convertToFormat(QImage::Format_ARGB32);
                    const int w = rgba.width();
                    const int h = rgba.height();
                    int leftBarX = w;
                    const int zMinBandY0 = int(0.56 * h);
                    const int zMinBandY1 = int(0.68 * h);
                    for (int y = zMinBandY0; y <= zMinBandY1; ++y) {
                        const QRgb *line = reinterpret_cast<const QRgb *>(rgba.constScanLine(y));
                        int run = 0;
                        for (int x = int(0.10 * w); x < int(0.35 * w); ++x) {
                            const QRgb px = line[x];
                            if (qBlue(px) - qRed(px) > 45 && qBlue(px) > 100) {
                                ++run;
                                if (run >= 4) {
                                    leftBarX = qMin(leftBarX, x - 3);
                                    break;
                                }
                            } else {
                                run = 0;
                            }
                        }
                    }
                    int labelMaxX = -1;
                    for (int y = zMinBandY0; y <= zMinBandY1; ++y) {
                        const QRgb *line = reinterpret_cast<const QRgb *>(rgba.constScanLine(y));
                        for (int x = int(0.10 * w); x < leftBarX - 1; ++x) {
                            const QRgb px = line[x];
                            if (qRed(px) < 160 && qGreen(px) < 160 && qBlue(px) < 160)
                                labelMaxX = qMax(labelMaxX, x);
                        }
                    }
                    CHECK192(leftBarX < w && labelMaxX > 0 && (leftBarX - labelMaxX) >= 4,
                             "c: 3D Bars Z-min label overlaps leftmost bar (labelMaxX="
                                     << labelMaxX << " leftBarX=" << leftBarX << ")");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 192d: 3D Function (z_rotation=38) unclipped across PNG / PDF / SVG / EMF
    // -------------------------------------------------------------------------
    {
        const QJsonObject pf = rpc.call(
                QStringLiteral("plot.3d_function"),
                QJsonObject{ { QStringLiteral("formula"), QStringLiteral("sin(sqrt(x*x+y*y))") },
                             { QStringLiteral("x_min"), -6.0 },
                             { QStringLiteral("x_max"), 6.0 },
                             { QStringLiteral("y_min"), -6.0 },
                             { QStringLiteral("y_max"), 6.0 },
                             { QStringLiteral("graph_name"), QStringLiteral("G192Func") } });
        CHECK192(!pf.contains(QStringLiteral("error")),
                 "d: plot.3d_function failed: " << compact192(pf));
        if (auto *g3f = qobject_cast<Graph3D *>(app->window(QStringLiteral("G192Func")))) {
            g3f->setTitle(QStringLiteral("3D Function"), Qt::black, g3f->titleFont());
            g3f->setRotation(30.0, 0.0, 38.0);
            verify3DExportsUnclipped(rpc, dir, QStringLiteral("G192Func"),
                                     QStringLiteral("func_z38"), 6);
        }
    }

    return (g192Failures == 0) ? 0 : 1;
}

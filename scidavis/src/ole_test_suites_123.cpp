#include "ole_test_common.h"

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>

#ifdef Q_OS_WIN
using std::max;
using std::min;
#include <objidl.h>
#include <gdiplus.h>
#endif

// =============================================================================
// Suite 123: new graphs have no layer / canvas fill (white at 0 % opacity, Origin's "None")
//   123a every way a layer is made starts unfilled: graph menu (multilayerPlot), Add Layer,
//        the Python SDK (plot.xy over JSON-RPC) and the style presets (ISIJ default etc.);
//        an inset keeps its white canvas, so it still hides the data behind it
//   123b screen: the page colour shows through the layer (white page stays white, a coloured
//        page is seen inside the plot area instead of a white box)
//   123c PNG: the layer adds no white box (coloured page / transparent export), PDF drawing
//        (exportPainter, the routine the PDF writer uses) likewise and the PDF is written
//   123d EMF / "Copy for PowerPoint": with an unfilled page the metafile is see-through over a
//        slide (whole page and single layer); the page colour, when set, is still drawn
//   123e project save / load: unfilled and explicitly coloured layers come back as saved; an
//        older file without the Background / CanvasBackground lines opens white as before
// =============================================================================

namespace {

int g123Failures = 0;

#define CHECK123(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g123Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard123
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard123()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard123()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard123
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard123(ApplicationWindow *w = nullptr) : win(w)
    {
        if (win) {
            win->setHeadlessMode(true);
            win->applyUserSettings();
            win->confirmCloseTable = false;
            win->confirmCloseMatrix = false;
            win->confirmClosePlot2D = false;
            win->confirmClosePlot3D = false;
            win->confirmCloseFolder = false;
            win->confirmCloseNotes = false;
        }
    }
    ~AppWinGuard123()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            win = nullptr;
        }
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppWinGuard123(const AppWinGuard123 &) = delete;
    AppWinGuard123 &operator=(const AppWinGuard123 &) = delete;
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

QJsonObject rpc123(PythonAutomationServer *srv, const QString &method, const QJsonObject &params)
{
    static int id = 12300;
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = ++id;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    const QJsonObject resp = srv->handleRpcRequest(req);
    QCoreApplication::processEvents();
    if (resp.contains(QStringLiteral("error")))
        std::cerr << "[INFO] 123: " << method.toStdString() << " error: "
                  << QJsonDocument(resp.value(QStringLiteral("error")).toObject())
                             .toJson(QJsonDocument::Compact)
                             .toStdString()
                  << "\n";
    return resp;
}

std::string col123(const QColor &c)
{
    return c.name(QColor::HexArgb).toStdString();
}

bool unfilled123(const Graph *g)
{
    if (!g || !g->plotWidget())
        return false;
    const Plot *p = g->plotWidget();
    return p->paletteBackgroundColor().alpha() == 0 && p->canvasBackground().alpha() == 0
            && !p->autoFillBackground() && !g->autoFillBackground();
}

std::string bgStr123(const Graph *g)
{
    if (!g || !g->plotWidget())
        return "(no layer)";
    return "layer " + col123(g->plotWidget()->paletteBackgroundColor()) + " canvas "
            + col123(g->plotWidget()->canvasBackground());
}

Table *table123(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 6, 2);
    for (int r = 0; r < 6; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r * r));
    }
    return t;
}

MultiLayer *graph123(ApplicationWindow *w, Table *t)
{
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    QCoreApplication::processEvents();
    return ml;
}

MultiLayer *findGraph123(ApplicationWindow *w, const QString &name)
{
    for (MyWidget *mw : w->windowsList()) {
        auto *ml = qobject_cast<MultiLayer *>(mw);
        if (ml && ml->name() == name)
            return ml;
    }
    return nullptr;
}

//! All pixels of a 7x7 patch around `c` satisfy `pred`.
template<typename P>
bool patch123(const QImage &img, const QPoint &c, P pred, QRgb *seen = nullptr)
{
    if (img.isNull())
        return false;
    for (int dy = -3; dy <= 3; ++dy) {
        for (int dx = -3; dx <= 3; ++dx) {
            const QPoint p = c + QPoint(dx, dy);
            if (!img.rect().contains(p))
                return false;
            const QRgb px = img.pixel(p);
            if (seen)
                *seen = px;
            if (!pred(px))
                return false;
        }
    }
    return true;
}

bool isRgb123(QRgb px, int r, int g, int b, int tol = 6)
{
    return qAlpha(px) >= 250 && std::abs(qRed(px) - r) <= tol && std::abs(qGreen(px) - g) <= tol
            && std::abs(qBlue(px) - b) <= tol;
}

std::string px123(QRgb px)
{
    return QColor::fromRgba(px).name(QColor::HexArgb).toStdString();
}

//! Centre of the layer's plot area in canvas-widget coordinates.
QPoint canvasCentre123(MultiLayer *ml, Graph *g)
{
    QWidget *cv = g->plotWidget()->canvas();
    return cv->mapTo(ml->canvasWidget(), cv->rect().center());
}

//! The page drawn the way the PDF writer draws it (MultiLayer::exportPainter) onto a transparent
//! ARGB image of the canvas size.
QImage exportPainterImage123(MultiLayer *ml)
{
    QWidget *cv = ml->canvasWidget();
    QImage img(cv->size(), QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    QPainter p(&img);
    ml->exportPainter(p, false, cv->rect(), cv->size());
    p.end();
    return img;
}

#ifdef Q_OS_WIN
//! Plays the EMF with GDI+ (as PowerPoint does) onto a magenta "slide".
QImage playEmfOnMagenta123(const QByteArray &emf, const QSize &sz)
{
    QImage img(sz, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(255, 0, 255));
    HENHMETAFILE h = SciDAVisEmf::createHemfFromBytes(emf);
    if (!h || !SciDAVisEmf::ensureGdiplusInitialized())
        return QImage();
    {
        Gdiplus::Bitmap bmp(sz.width(), sz.height(), img.bytesPerLine(), PixelFormat32bppPARGB,
                            img.bits());
        Gdiplus::Graphics gfx(&bmp);
        Gdiplus::Metafile meta(h, FALSE);
        gfx.DrawImage(&meta, Gdiplus::Rect(0, 0, sz.width(), sz.height()));
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    DeleteEnhMetaFile(h);
    return img.convertToFormat(QImage::Format_ARGB32);
}
#endif

} // namespace

int runSuite123TransparentGraphBackgroundDefault(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "[INFO] Running Suite 123: new graphs have no layer / canvas fill (screen, PNG, "
                 "PDF, EMF, project round-trip)...\n";
    g123Failures = 0;
    NonInteractiveGuard123 niGuard;

    QTemporaryDir tmp;
    CHECK_COND(tmp.isValid(), "123: temporary folder");
    const QString prj = tmp.filePath(QStringLiteral("bg_123.sciprj"));
    const QString prjLegacy = tmp.filePath(QStringLiteral("bg_123_legacy.sciprj"));

    {
        AppWinGuard123 w(new ApplicationWindow());
        Table *t = table123(w, QStringLiteral("T123"));

        // ---- 123a: every way a layer is made starts unfilled -----------------------------------
        MultiLayer *ml = graph123(w, t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK_COND(g && g->plotWidget(), "123a: graph menu made no layer");
        ml->setName(QStringLiteral("G123Plain"));
        CHECK123(unfilled123(g), "123a: new graph is filled: " << bgStr123(g));
        CHECK123(g->plotWidget()->paletteBackgroundColor().rgb() == QColor(Qt::white).rgb()
                         && g->plotWidget()->canvasBackground().rgb() == QColor(Qt::white).rgb(),
                 "123a: the unfilled colour is not white at 0 % (100 % in Plot Details would not "
                 "give white): "
                         << bgStr123(g));

        Graph *g2 = ml->addLayer();
        CHECK123(unfilled123(g2), "123a: Add Layer made a filled layer: " << bgStr123(g2));
        ml->removeLayer();
        QCoreApplication::processEvents();

        PythonAutomationServer *srv = w->pythonAutomationServer();
        CHECK_COND(srv != nullptr, "123a: pythonAutomationServer null");
        const QJsonObject r = rpc123(srv, QStringLiteral("plot.xy"),
                                     QJsonObject{ { "table", "T123" },
                                                  { "x_col", t->colName(0) },
                                                  { "y_cols", QJsonArray{ t->colName(1) } },
                                                  { "graph_name", "G123Sdk" } });
        CHECK123(!r.contains(QStringLiteral("error")), "123a: plot.xy failed");
        MultiLayer *mlSdk = findGraph123(w, QStringLiteral("G123Sdk"));
        Graph *gSdk = mlSdk ? mlSdk->activeGraph() : nullptr;
        CHECK123(unfilled123(gSdk), "123a: SDK plot.xy graph is filled: " << bgStr123(gSdk));

        for (const char *pid : { "isij_85mm", "lab_slide_83mm", "journal_2col_175mm" }) {
            MultiLayer *mlP = graph123(w, t);
            CHECK123(mlP && mlP->applyStylePresetById(QString::fromLatin1(pid)),
                     "123a: preset " << pid << " was not applied");
            Graph *gp = mlP ? mlP->activeGraph() : nullptr;
            CHECK123(unfilled123(gp), "123a: preset " << pid << " filled the layer: "
                                                      << bgStr123(gp));
            CHECK123(mlP && mlP->pageBackgroundColor() == QColor(Qt::white),
                     "123a: preset " << pid << " changed the page colour to "
                                     << (mlP ? col123(mlP->pageBackgroundColor()) : ""));
        }

        // ---- 123b: screen -----------------------------------------------------------------------
        CHECK123(ml->pageBackgroundColor() == QColor(255, 255, 255, 0),
                 "123b: the page colour of a new graph is no longer transparent white: "
                         << col123(ml->pageBackgroundColor()));
        ml->resize(640, 560);
        QCoreApplication::processEvents();
        g->replot();
        {
            const QImage screenWhite = ml->canvasWidget()->grab().toImage().convertToFormat(
                    QImage::Format_ARGB32);
            const QPoint c = canvasCentre123(ml, g);
            QRgb seen = 0;
            CHECK123(patch123(screenWhite, c, [](QRgb px) { return isRgb123(px, 255, 255, 255); }, &seen),
                     "123b: the white page does not show inside the plot area on screen (pixel "
                             << px123(seen) << " at " << c.x() << "," << c.y() << ")");
            ml->setPageBackgroundColor(QColor(255, 240, 160));
            QCoreApplication::processEvents();
            const QImage screenTinted = ml->canvasWidget()->grab().toImage().convertToFormat(
                    QImage::Format_ARGB32);
            CHECK123(patch123(screenTinted, c, [](QRgb px) { return isRgb123(px, 255, 240, 160); },
                              &seen),
                     "123b: a coloured page is covered by the layer on screen (pixel "
                             << px123(seen) << ")");
        }

        // ---- 123c: PNG and PDF ------------------------------------------------------------------
        {
            // Coloured page, opaque PNG: the page colour, not a white layer box.
            const QString png = tmp.filePath(QStringLiteral("page_123.png"));
            QString err;
            CHECK123(ml->exportImageChecked(png, -1, false, 96, &err),
                     "123c: PNG export failed: " << err.toStdString());
            QImage img(png);
            img = img.convertToFormat(QImage::Format_ARGB32);
            QRgb seen = 0;
            const QPoint mid(img.width() / 2, img.height() / 2);
            CHECK123(patch123(img, mid, [](QRgb px) { return isRgb123(px, 255, 240, 160); },
                              &seen),
                     "123c: PNG plot area is not the page colour (pixel " << px123(seen) << ")");

            // Transparent PNG: see-through as before.
            const QString pngT = tmp.filePath(QStringLiteral("page_123_t.png"));
            CHECK123(ml->exportImageChecked(pngT, -1, true, 96, &err),
                     "123c: transparent PNG export failed: " << err.toStdString());
            QImage imgT(pngT);
            imgT = imgT.convertToFormat(QImage::Format_ARGB32);
            CHECK123(patch123(imgT, QPoint(imgT.width() / 2, imgT.height() / 2),
                              [](QRgb px) { return qAlpha(px) == 0; }, &seen),
                     "123c: transparent PNG is not see-through (pixel " << px123(seen) << ")");

            // Unfilled page: transparent=false PNG composites onto opaque white; transparent=true keeps alpha=0.
            ml->setPageBackgroundColor(QColor(255, 255, 255, 0));
            QCoreApplication::processEvents();
            const QString pngN = tmp.filePath(QStringLiteral("page_123_n.png"));
            CHECK123(ml->exportImageChecked(pngN, -1, false, 96, &err),
                     "123c: PNG export (unfilled page) failed: " << err.toStdString());
            QImage imgN(pngN);
            CHECK123(!imgN.isNull() && !imgN.hasAlphaChannel(),
                     "123c: opaque PNG of an unfilled page unexpectedly retained alpha");
            imgN = imgN.convertToFormat(QImage::Format_ARGB32);
            CHECK123(patch123(imgN, QPoint(imgN.width() / 2, imgN.height() / 2),
                              [](QRgb px) { return isRgb123(px, 255, 255, 255); }, &seen),
                     "123c: opaque PNG of an unfilled page is not white (pixel " << px123(seen)
                                                                               << ")");

            const QString pngNT = tmp.filePath(QStringLiteral("page_123_nt.png"));
            CHECK123(ml->exportImageChecked(pngNT, -1, true, 96, &err),
                     "123c: transparent PNG export (unfilled page) failed: " << err.toStdString());
            QImage imgNT(pngNT);
            imgNT = imgNT.convertToFormat(QImage::Format_ARGB32);
            CHECK123(patch123(imgNT, QPoint(imgNT.width() / 2, imgNT.height() / 2),
                              [](QRgb px) { return qAlpha(px) == 0; }, &seen),
                     "123c: transparent PNG of an unfilled page is not see-through (pixel "
                             << px123(seen) << ")");

            // PDF drawing (exportPainter) adds no layer / canvas fill; the PDF itself is written.
            const QImage vec = exportPainterImage123(ml);
            CHECK123(patch123(vec, canvasCentre123(ml, g), [](QRgb px) { return qAlpha(px) == 0; },
                              &seen),
                     "123c: the PDF drawing fills the layer (pixel " << px123(seen) << ")");
            const QString pdf = tmp.filePath(QStringLiteral("page_123.pdf"));
            CHECK123(ml->exportVectorChecked(pdf, 0, true, false, QPageSize(QPageSize::Custom),
                                             QPageLayout::Portrait, &err)
                             && QFileInfo(pdf).size() > 0,
                     "123c: PDF export failed: " << err.toStdString());
        }

        // ---- 123d: EMF / Copy for PowerPoint ----------------------------------------------------
#ifdef Q_OS_WIN
        {
            // Unfilled page: the whole-page EMF and the single-layer EMF are see-through.
            for (int single = 0; single <= 1; ++single) {
                const OleRenderedGraph rg =
                        SciDAVisEmf::renderMultiLayer(ml, single ? g : nullptr, false);
                CHECK123(!rg.emfBytes.isEmpty(), "123d: no EMF (single=" << single << ")");
                const QSize sz = rg.pixelSize.isValid() ? rg.pixelSize : QSize(400, 400);
                const QImage slide = playEmfOnMagenta123(rg.emfBytes, sz);
                QRgb seen = 0;
                CHECK123(patch123(slide, QPoint(sz.width() / 2, sz.height() / 2),
                                  [](QRgb px) { return isRgb123(px, 255, 0, 255, 10); }, &seen),
                         "123d: EMF (single=" << single
                                              << ") hides the slide behind the plot area (pixel "
                                              << px123(seen) << ")");
            }
            // A page colour that is set is still drawn (white page = white box on the slide).
            ml->setPageBackgroundColor(QColor(Qt::white));
            QCoreApplication::processEvents();
            const OleRenderedGraph rgW = SciDAVisEmf::renderMultiLayer(ml, nullptr, false);
            const QSize szW = rgW.pixelSize.isValid() ? rgW.pixelSize : QSize(400, 400);
            const QImage slideW = playEmfOnMagenta123(rgW.emfBytes, szW);
            QRgb seen = 0;
            CHECK123(patch123(slideW, QPoint(szW.width() / 2, szW.height() / 2),
                              [](QRgb px) { return isRgb123(px, 255, 255, 255); }, &seen),
                     "123d: EMF of a white page lost the page colour (pixel " << px123(seen)
                                                                              << ")");
        }
#endif

        // ---- 123e (save): unfilled + explicitly coloured layers --------------------------------
        MultiLayer *mlC = graph123(w, t);
        CHECK_COND(mlC && mlC->activeGraph(), "123e: second graph");
        mlC->setName(QStringLiteral("G123Colored"));
        mlC->activeGraph()->setBackgroundColor(QColor(200, 220, 255));
        mlC->activeGraph()->setCanvasBackground(QColor(Qt::white));
        QCoreApplication::processEvents();
        CHECK_COND(w->saveFolder(w->projectFolder(), prj), "123e: saving the project failed");
    }

    // ---- 123e (reopen) ---------------------------------------------------------------------------
    {
        AppWinGuard123 rd(new ApplicationWindow());
        CHECK_COND(rd->loadProject(prj), "123e: reopening the project failed");
        QCoreApplication::processEvents();
        MultiLayer *mlP = findGraph123(rd, QStringLiteral("G123Plain"));
        Graph *gP = mlP ? mlP->activeGraph() : nullptr;
        CHECK123(gP && gP->plotWidget()->paletteBackgroundColor().alpha() == 0
                         && gP->plotWidget()->canvasBackground().alpha() == 0,
                 "123e: the unfilled layer came back filled: " << bgStr123(gP));
        MultiLayer *mlC = findGraph123(rd, QStringLiteral("G123Colored"));
        Graph *gC = mlC ? mlC->activeGraph() : nullptr;
        CHECK123(gC && gC->plotWidget()->paletteBackgroundColor() == QColor(200, 220, 255)
                         && gC->plotWidget()->canvasBackground() == QColor(Qt::white),
                 "123e: the coloured layer changed: " << bgStr123(gC));
    }

    // ---- 123e (older file without the background lines) ------------------------------------------
    {
        QFile f(prj);
        CHECK_COND(f.open(QIODevice::ReadOnly), "123e: reading the saved project");
        const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        f.close();
        QStringList legacy;
        int dropped = 0;
        for (const QString &ln : lines) {
            if (ln.startsWith(QLatin1String("Background\t"))
                || ln.startsWith(QLatin1String("CanvasBackground\t"))) {
                ++dropped;
                continue;
            }
            legacy << ln;
        }
        CHECK123(dropped >= 4, "123e: the project has " << dropped
                                                        << " background lines (expected 4)");
        QFile lf(prjLegacy);
        CHECK_COND(lf.open(QIODevice::WriteOnly | QIODevice::Truncate),
                   "123e: writing the legacy project");
        lf.write(legacy.join(QLatin1Char('\n')).toUtf8());
        lf.close();

        AppWinGuard123 lg(new ApplicationWindow());
        CHECK_COND(lg->loadProject(prjLegacy), "123e: opening the legacy project failed");
        QCoreApplication::processEvents();
        for (const char *name : { "G123Plain", "G123Colored" }) {
            MultiLayer *mlL = findGraph123(lg, QString::fromLatin1(name));
            Graph *gL = mlL ? mlL->activeGraph() : nullptr;
            CHECK123(gL && gL->plotWidget()->paletteBackgroundColor() == QColor(Qt::white)
                             && gL->plotWidget()->canvasBackground() == QColor(Qt::white),
                     "123e: " << name << " from a file without background lines is not white: "
                              << bgStr123(gL));
        }
    }

    if (g123Failures > 0) {
        std::cerr << "[FAIL] Suite 123: " << g123Failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "[PASS] Suite 123: new graphs are unfilled; screen, PNG, PDF, EMF and project "
                 "round-trip behave\n";
    return 0;
}

#include "ole_test_common.h"

#include <QBuffer>
#include <QClipboard>
#include <QMimeData>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>

#include <cmath>
#include <functional>
#include <limits>
#include <vector>

#ifdef Q_OS_WIN
using std::max;
using std::min;
#include <objidl.h>
#include <gdiplus.h>
#endif

// =============================================================================
// Suite 117: "Copy for PowerPoint" clipboard payload and EMF drawing regressions
//   The EMF is played back the way the consumers do (GDI+ for the EMF+ records like Office,
//   PlayEnhMetaFile for the GDI records) and compared with the screen drawing (the
//   exportPainter raster that renderMultiLayer() also returns as DIB).
//   117a translucent fills: no gamma-corrected compositing recorded in EMF+ (histogram bars
//        and alpha fills came out much lighter in PowerPoint/Word and in the PNG)
//   117b dashed / dotted lines keep Qt's pattern and the cap's extension (GDI+ dot was 1-1)
//   117c hatched fills are vector lines, not a 96 dpi emulation bitmap with a blurred outline
//   117d CF_DIB of the OLE data object states the graph's physical size (was ~64 %)
//   117e a devicePixelRatio 1.5 grab (3D graph on a scaled display) keeps its logical size
//   117f static clipboard fallback: EMF, PNG and DIB state the same size (real clipboard;
//        text on the clipboard is put back afterwards)
//   117g no GDI / USER handle growth over repeated renders
//   TG117_DUMP=<folder> additionally writes screen / EMF+ / GDI pictures of many graph kinds
//   (Japanese text, log axis, error bars, heatmaps, NaN, 1e300, empty, patterns ...) there.
// =============================================================================

namespace {

int g117Failures = 0;

#define CHECK117(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g117Failures;                                                                        \
        }                                                                                          \
    } while (0)

#ifdef Q_OS_WIN

struct AppWinGuard117
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard117(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            MultiLayer::setNewGraphStylePresetId(QString());
        }
    }
    ~AppWinGuard117()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

//! CF_DIB bytes (32 bpp BI_RGB, bottom-up or top-down) -> QImage
QImage dibToImage117(const QByteArray &dib)
{
    if (dib.size() < int(sizeof(BITMAPINFOHEADER)))
        return {};
    BITMAPINFOHEADER bih{};
    std::memcpy(&bih, dib.constData(), sizeof(bih));
    if (bih.biBitCount != 32 || bih.biWidth <= 0 || bih.biHeight == 0)
        return {};
    const int w = bih.biWidth;
    const int h = std::abs(bih.biHeight);
    const bool bottomUp = bih.biHeight > 0;
    const int stride = w * 4;
    if (dib.size() < int(bih.biSize) + stride * h)
        return {};
    QImage img(w, h, QImage::Format_RGB32);
    const char *src = dib.constData() + bih.biSize;
    for (int y = 0; y < h; ++y) {
        const int sy = bottomUp ? (h - 1 - y) : y;
        std::memcpy(img.scanLine(y), src + sy * stride, size_t(stride));
    }
    return img;
}

//! Calls fn(type, flags, dataPtr, dataSize) for every EMF+ record embedded in the EMF.
void forEachEmfPlusRecord117(const QByteArray &emf,
                             const std::function<void(quint16, quint16, const uchar *, quint32)> &fn)
{
    const auto *raw = reinterpret_cast<const uchar *>(emf.constData());
    const size_t total = size_t(emf.size());
    size_t pos = 0;
    while (pos + 8 <= total) {
        quint32 type = 0, size = 0;
        std::memcpy(&type, raw + pos, 4);
        std::memcpy(&size, raw + pos + 4, 4);
        if (size < 8 || pos + size > total)
            break;
        if (type == EMR_GDICOMMENT && size >= 16) {
            quint32 cb = 0, sig = 0;
            std::memcpy(&cb, raw + pos + 8, 4);
            std::memcpy(&sig, raw + pos + 12, 4);
            if (sig == 0x2B464D45u) {
                const size_t end = std::min(pos + size, pos + 12 + size_t(cb));
                size_t off = pos + 16;
                while (off + 12 <= end) {
                    quint16 t = 0, f = 0;
                    quint32 sz = 0, dsz = 0;
                    std::memcpy(&t, raw + off, 2);
                    std::memcpy(&f, raw + off + 2, 2);
                    std::memcpy(&sz, raw + off + 4, 4);
                    std::memcpy(&dsz, raw + off + 8, 4);
                    if (sz < 12 || off + sz > end)
                        break;
                    fn(t, f, raw + off + 12, dsz);
                    off += sz;
                }
            }
        }
        if (type == EMR_EOF)
            break;
        pos += size;
    }
}

//! Plays the EMF with GDI+ (the EMF+ records, as Office does) onto white. `outerQuality` is the
//! compositing quality of the target Graphics (a player's own default state).
QImage playEmfPlus117(const QByteArray &emf, const QSize &sz,
                      Gdiplus::CompositingQuality outerQuality = Gdiplus::CompositingQualityDefault)
{
    QImage img(sz, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    HENHMETAFILE h = SciDAVisEmf::createHemfFromBytes(emf);
    if (!h || !SciDAVisEmf::ensureGdiplusInitialized())
        return img;
    {
        Gdiplus::Bitmap bmp(sz.width(), sz.height(), img.bytesPerLine(), PixelFormat32bppPARGB,
                            img.bits());
        Gdiplus::Graphics gfx(&bmp);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        gfx.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        gfx.SetCompositingQuality(outerQuality);
        Gdiplus::Metafile meta(h, FALSE);
        gfx.DrawImage(&meta, Gdiplus::Rect(0, 0, sz.width(), sz.height()));
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    DeleteEnhMetaFile(h);
    return img.convertToFormat(QImage::Format_RGB32);
}

//! Plays the down-level GDI records only (PlayEnhMetaFile), as older/other consumers do.
QImage playEmfGdi117(const QByteArray &emf, const QSize &sz)
{
    QImage out(sz, QImage::Format_RGB32);
    out.fill(Qt::white);
    HENHMETAFILE h = SciDAVisEmf::createHemfFromBytes(emf);
    if (!h)
        return out;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sz.width();
    bmi.bmiHeader.biHeight = -sz.height();
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HDC memDc = CreateCompatibleDC(nullptr);
    HBITMAP hBmp = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (memDc && hBmp && bits) {
        std::memset(bits, 0xFF, size_t(sz.width()) * size_t(sz.height()) * 4);
        HGDIOBJ old = SelectObject(memDc, hBmp);
        RECT rc{ 0, 0, sz.width(), sz.height() };
        PlayEnhMetaFile(memDc, h, &rc);
        GdiFlush();
        SelectObject(memDc, old);
        for (int y = 0; y < sz.height(); ++y)
            std::memcpy(out.scanLine(y), static_cast<uchar *>(bits) + size_t(y) * sz.width() * 4,
                        size_t(sz.width()) * 4);
    }
    if (hBmp)
        DeleteObject(hBmp);
    if (memDc)
        DeleteDC(memDc);
    DeleteEnhMetaFile(h);
    return out;
}

//! Fraction of 6x6 blocks whose mean grey level differs by more than `thr`.
double blockDiff117(const QImage &a, const QImage &b, int thr = 40, QImage *diffOut = nullptr)
{
    if (a.size() != b.size() || a.isNull())
        return 1.0;
    const int B = 6;
    const int bw = a.width() / B, bh = a.height() / B;
    if (bw <= 0 || bh <= 0)
        return 1.0;
    if (diffOut) {
        *diffOut = QImage(bw, bh, QImage::Format_RGB32);
        diffOut->fill(Qt::white);
    }
    int bad = 0;
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            double sa = 0, sb = 0;
            for (int y = 0; y < B; ++y) {
                const QRgb *la = reinterpret_cast<const QRgb *>(a.constScanLine(by * B + y));
                const QRgb *lb = reinterpret_cast<const QRgb *>(b.constScanLine(by * B + y));
                for (int x = 0; x < B; ++x) {
                    sa += qGray(la[bx * B + x]);
                    sb += qGray(lb[bx * B + x]);
                }
            }
            const double d = std::fabs(sa - sb) / (B * B);
            if (d > thr) {
                ++bad;
                if (diffOut)
                    diffOut->setPixel(bx, by, sa < sb ? qRgb(255, 0, 0) : qRgb(0, 0, 255));
            }
        }
    }
    return double(bad) / double(bw * bh);
}

struct Rendered117
{
    OleRenderedGraph rg;
    QImage ref;  // exportPainter raster (the DIB of the payload)
    QImage plus; // EMF+ playback
    QImage gdi;  // GDI playback
};

Rendered117 render117(MultiLayer *ml, Graph *single = nullptr)
{
    Rendered117 r;
    r.rg = SciDAVisEmf::renderMultiLayer(ml, single, true);
    r.ref = dibToImage117(r.rg.dibBytes);
    if (!r.ref.isNull()) {
        r.plus = playEmfPlus117(r.rg.emfBytes, r.ref.size(),
                                Gdiplus::CompositingQualityHighQuality);
        r.gdi = playEmfGdi117(r.rg.emfBytes, r.ref.size());
    }
    return r;
}

void dump117(const QString &dir, const QString &name, const Rendered117 &r)
{
    if (dir.isEmpty() || r.ref.isNull())
        return;
    QImage dPlus, dGdi;
    const double fPlus = blockDiff117(r.ref, r.plus, 40, &dPlus);
    const double fGdi = blockDiff117(r.ref, r.gdi, 40, &dGdi);
    std::cout << "[DUMP117] " << name.toStdString() << " ref=" << r.ref.width() << "x"
              << r.ref.height() << " extentHm=" << r.rg.extentHm.cx << "x" << r.rg.extentHm.cy
              << " emf=" << r.rg.emfBytes.size() << " diffPlus=" << fPlus << " diffGdi=" << fGdi
              << "\n";
    QStringList cq;
    forEachEmfPlusRecord117(r.rg.emfBytes, [&](quint16 t, quint16 f, const uchar *, quint32) {
        if (t == 0x4024)
            cq << QString::number(f & 0xFF);
    });
    std::cout << "[DUMP117]   compositingQuality records: " << cq.join(",").left(80).toStdString()
              << "\n";
    const int w = r.ref.width(), h = r.ref.height();
    QImage side(w * 3, h, QImage::Format_RGB32);
    side.fill(Qt::white);
    {
        QPainter p(&side);
        p.drawImage(0, 0, r.ref);
        p.drawImage(w, 0, r.plus);
        p.drawImage(2 * w, 0, r.gdi);
        p.setPen(Qt::red);
        p.drawLine(w, 0, w, h);
        p.drawLine(2 * w, 0, 2 * w, h);
    }
    const double s = std::min(1.0, 1800.0 / side.width());
    side.scaled(int(side.width() * s), int(side.height() * s), Qt::KeepAspectRatio,
                Qt::SmoothTransformation)
            .save(dir + "/" + name + "_side.png");
    r.ref.save(dir + "/" + name + "_ref.png");
    r.plus.save(dir + "/" + name + "_plus.png");
    r.gdi.save(dir + "/" + name + "_gdi.png");
    dPlus.save(dir + "/" + name + "_dplus.png");
    dGdi.save(dir + "/" + name + "_dgdi.png");
}

Table *makeTable117(ApplicationWindow *app, const QString &name, int rows,
                    const std::function<double(int, int)> &f, int cols = 2)
{
    Table *t = app->newTable(name, rows, cols);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            const double v = f(r, c);
            if (std::isfinite(v))
                t->setCell(r, c, v);
        }
    return t;
}

void exploreDump117(ApplicationWindow *app, const QString &dir)
{
    QDir().mkpath(dir);
    auto finish = [&](MultiLayer *ml, const QString &name) {
        if (!ml)
            return;
        ml->resize(560, 460);
        for (Graph *g : ml->layersList()) {
            g->replot();
        }
        QApplication::processEvents();
        dump117(dir, name, render117(ml));
    };

    // 1. Japanese titles, micro, Angstrom, superscript/subscript, legend
    {
        Table *t = makeTable117(app, "Jp117", 20, [](int r, int c) {
            return c == 0 ? r * 0.5 : std::sin(r * 0.3) * 10 + 20;
        });
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            g->setAxisTitle(QwtPlot::xBottom, QString::fromUtf8("温度 T / μK (Å<sup>-1</sup>)"));
            g->setAxisTitle(QwtPlot::yLeft, QString::fromUtf8("応力 σ<sub>y</sub> / MPa·m<sup>1/2</sup>"));
            g->setTitle(QString::fromUtf8("水素脆化 試験 ΔK"));
            g->newLegend(QString::fromUtf8("\\l(1) 試料 A（時効）"));
        }
        finish(ml, "01_japanese");
    }
    // 1b. Japanese font family
    {
        Table *t = makeTable117(app, "JpF117", 10, [](int r, int c) { return c == 0 ? r : r * r; });
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            QFont jf(QString::fromUtf8("游ゴシック"), 14);
            g->setAxisTitleFont(QwtPlot::xBottom, jf);
            g->setAxisTitleFont(QwtPlot::yLeft, QFont(QStringLiteral("MS Gothic"), 14));
            g->setAxisTitle(QwtPlot::xBottom, QString::fromUtf8("時間 / 秒"));
            g->setAxisTitle(QwtPlot::yLeft, QString::fromUtf8("水素量 / 質量ppm"));
        }
        finish(ml, "01b_jpfont");
    }
    // 2. log axis + error bars
    {
        Table *t = makeTable117(app, "Log117", 12, [](int r, int c) {
            return c == 0 ? r + 1 : (c == 1 ? std::pow(10.0, r * 0.4) : std::pow(10.0, r * 0.4) * 0.3);
        }, 3);
        t->setColPlotDesignation(2, SciDAVis::yErr);
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            g->addErrorBars(t->colName(1), t, t->colName(2), QwtErrorPlotCurve::Vertical);
            g->setScale(QwtPlot::yLeft, 0.5, 1e5, 0.0, 5, 5, 1);
        }
        finish(ml, "02_log_err");
    }
    // 3. translucent area fill
    {
        Table *t = makeTable117(app, "Area117", 30, [](int r, int c) {
            return c == 0 ? r : 5 + 4 * std::sin(r * 0.25);
        });
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Area);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g)
            g->setCurveBrush(0, QBrush(QColor(255, 0, 0, 100)));
        finish(ml, "03_area_alpha");
    }
    // 4. bars and histogram
    {
        Table *t = makeTable117(app, "Bar117", 8, [](int r, int c) { return c == 0 ? r : (r % 4) + 1; });
        finish(app->multilayerPlot(t, QStringList() << t->colName(1), Graph::VerticalBars), "04_bars");
        Table *th = makeTable117(app, "Hist117", 200, [](int r, int) {
            return std::sin(r * 12.9898) * 43758.5453 - std::floor(std::sin(r * 12.9898) * 43758.5453);
        }, 1);
        finish(app->multilayerPlot(th, QStringList() << th->colName(0), Graph::Histogram), "04b_hist");
    }
    // 5. heatmap / contour
    {
        Matrix *m = app->newMatrix(QStringLiteral("Mat117"), 30, 30);
        for (int r = 0; r < 30; ++r)
            for (int c = 0; c < 30; ++c)
                m->setCell(r, c, std::sin(r * 0.2) * std::cos(c * 0.2));
        finish(app->plotSpectrogram(m, Graph::ColorMap), "05_heatmap");
        finish(app->plotSpectrogram(m, Graph::ContourMap), "05b_contour");
        finish(app->plotSpectrogram(m, Graph::GrayMap), "05c_gray");
    }
    // 6. NaN in data, and huge values
    {
        Table *t = makeTable117(app, "Nan117", 20, [](int r, int c) {
            if (c == 1 && (r == 5 || r == 6))
                return std::numeric_limits<double>::quiet_NaN();
            return c == 0 ? r : r * 0.7;
        });
        finish(app->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols), "06_nan");
        Table *t2 = makeTable117(app, "Huge117", 10, [](int r, int c) {
            return c == 0 ? r : (r == 4 ? 1e300 : r * 1.0);
        });
        finish(app->multilayerPlot(t2, QStringList() << t2->colName(1), Graph::LineSymbols), "06b_huge");
        Table *t3 = makeTable117(app, "Huge117b", 10, [](int r, int c) {
            return c == 0 ? r : 1e300 * (r + 1);
        });
        finish(app->multilayerPlot(t3, QStringList() << t3->colName(1), Graph::LineSymbols), "06c_hugeall");
    }
    // 7. empty graph
    {
        MultiLayer *ml = app->multilayerPlot(QStringLiteral("Empty117"));
        if (ml && ml->layers() == 0)
            ml->addLayer();
        finish(ml, "07_empty");
    }
    // 8. extreme aspect ratio & multi layers
    {
        Table *t = makeTable117(app, "Wide117", 50, [](int r, int c) { return c == 0 ? r : std::cos(r * 0.3); });
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        if (ml) {
            ml->resize(1400, 220);
            QApplication::processEvents();
            for (Graph *g : ml->layersList())
                g->replot();
            dump117(dir, "08_wide", render117(ml));
        }
        MultiLayer *ml2 = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        if (ml2) {
            ml2->addLayer();
            ml2->setCols(2);
            ml2->setRows(1);
            ml2->arrangeLayers(false, false);
        }
        finish(ml2, "08b_twolayers");
    }
    // 9. dashed thick lines with all symbol kinds
    {
        Table *t = makeTable117(app, "Dash117", 12, [](int r, int c) { return c == 0 ? r : r * (c); }, 4);
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2) << t->colName(3),
                                             Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            for (int i = 0; i < g->curves(); ++i) {
                if (QwtPlotCurve *c = g->curve(i)) {
                    QPen p = c->pen();
                    p.setWidthF(3.0);
                    p.setStyle(i == 0 ? Qt::DashLine : (i == 1 ? Qt::DotLine : Qt::DashDotLine));
                    c->setPen(p);
                }
            }
        }
        finish(ml, "09_dash");
    }
    // 10. isij preset (physical page in mm)
    {
        MultiLayer::setNewGraphStylePresetId(QStringLiteral("isij_85mm"));
        Table *t = makeTable117(app, "Isij117", 20, [](int r, int c) { return c == 0 ? r : r * r * 0.1; });
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        MultiLayer::setNewGraphStylePresetId(QString());
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            g->setAxisTitle(QwtPlot::xBottom, QString::fromUtf8("ひずみ ε / %"));
            g->setAxisTitle(QwtPlot::yLeft, QString::fromUtf8("公称応力 / MPa"));
        }
        if (ml) {
            ml->applyStylePresetById(QStringLiteral("isij_85mm"));
            QApplication::processEvents();
            std::cout << "[DUMP117] isij page unit " << int(ml->pageUnit()) << " "
                      << ml->pageWidthPhysical() << " x " << ml->pageHeightPhysical()
                      << " canvas " << ml->canvasWidget()->width() << "x"
                      << ml->canvasWidget()->height() << " layer "
                      << (g ? g->width() : 0) << "x" << (g ? g->height() : 0) << "\n";
            dump117(dir, "10_isij", render117(ml));
            if (g)
                dump117(dir, "10b_isij_layer", render117(ml, g));
        }
    }
    // 11. caps on dotted lines
    {
        Table *t = makeTable117(app, "Cap117", 2, [](int r, int c) { return c == 0 ? r * 10 : c * 2; }, 4);
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2) << t->colName(3),
                                             Graph::Line);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            const Qt::PenCapStyle caps[3] = { Qt::FlatCap, Qt::SquareCap, Qt::RoundCap };
            for (int i = 0; i < g->curves() && i < 3; ++i) {
                if (QwtPlotCurve *c = g->curve(i)) {
                    QPen p(QColor(200, 0, 0), 4.0, Qt::DotLine, caps[i]);
                    c->setPen(p);
                }
            }
        }
        finish(ml, "11_caps");
    }
    // 12. markers: rotated/framed text, arrow, pattern bars, transparent page, translucent symbols
    {
        Table *t = makeTable117(app, "Mk117", 8, [](int r, int c) { return c == 0 ? r : (r % 3) + 2; });
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::VerticalBars);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            g->setCurveBrush(0, QBrush(QColor(0, 0, 200), Qt::BDiagPattern));
            Legend *lg = g->newLegend(QString::fromUtf8("回転 90° テキスト"));
            if (lg) {
                lg->setAngle(90);
                lg->setFrameStyle(1);
                lg->setOriginCoord(3, 3);
            }
            Legend *lg2 = g->newLegend(QString::fromUtf8("45° x<sup>2</sup>"));
            if (lg2) {
                lg2->setAngle(45);
                lg2->setOriginCoord(5, 3.5);
            }
            ArrowMarker *am = new ArrowMarker();
            am->setStartPoint(1.0, 4.0);
            am->setEndPoint(4.0, 2.5);
            am->setWidthF(2.0);
            am->setColor(Qt::darkGreen);
            g->addArrow(am);
            delete am;
        }
        finish(ml, "12_markers");
        if (ml) {
            ml->setPageBackgroundColor(QColor(255, 255, 255, 0));
            finish(ml, "12b_transparent_page");
        }
    }
    // 12c. other patterns
    {
        Table *t = makeTable117(app, "Pat117", 6, [](int r, int c) { return c == 0 ? r : (r % 3) + c; }, 4);
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2) << t->colName(3),
                                             Graph::VerticalBars);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            g->setCurveBrush(0, QBrush(QColor(200, 0, 0), Qt::CrossPattern));
            g->setCurveBrush(1, QBrush(QColor(0, 120, 0), Qt::FDiagPattern));
            g->setCurveBrush(2, QBrush(QColor(0, 0, 0), Qt::Dense5Pattern));
        }
        finish(ml, "12c_patterns");
    }
    // 13. translucent symbols (scatter, alpha fill)
    {
        Table *t = makeTable117(app, "Sym117", 40, [](int r, int c) { return c == 0 ? r : std::sin(r * 0.4); });
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            if (QwtPlotCurve *c = g->curve(0)) {
                QwtSymbol s = c->symbol();
                s.setBrush(QBrush(QColor(0, 120, 0, 90)));
                s.setPen(QPen(QColor(0, 80, 0, 160), 1.5));
                s.setSize(QSize(18, 18));
                s.setStyle(QwtSymbol::Ellipse);
                c->setSymbol(s);
            }
        }
        finish(ml, "13_alpha_symbols");
        // GDI handle and EMF size stability over repeated copies
        const DWORD gdi0 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        const DWORD usr0 = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        int sz0 = -1;
        bool sizeStable = true;
        for (int i = 0; i < 12; ++i) {
            const OleRenderedGraph rg = SciDAVisEmf::renderMultiLayer(ml, nullptr, i % 2 == 0);
            if (sz0 < 0)
                sz0 = rg.emfBytes.size();
            else if (rg.emfBytes.size() != sz0)
                sizeStable = false;
            (void)SciDAVisOle::renderEmfToPng(rg.emfBytes, rg.extentHm);
        }
        const DWORD gdi1 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        const DWORD usr1 = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        std::cout << "[DUMP117] GDI objects " << gdi0 << " -> " << gdi1 << ", USER " << usr0
                  << " -> " << usr1 << ", emf size stable=" << sizeStable << "\n";
    }
    // 14. OLE data object: CF_DIB / PNG / descriptor consistency
    {
        Table *t = makeTable117(app, "Dib117", 10, [](int r, int c) { return c == 0 ? r : r; });
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        if (ml) {
            const OleRenderedGraph rg = SciDAVisEmf::renderMultiLayer(ml, nullptr, false);
            SciDAVisOle::OleGraphPayload pay;
            pay.projectBytes = SciDAVisOle::buildEmbeddedProjectBytes(app, ml, SciDAVisOle::EmbedScope::GraphOnly);
            pay.targetWindow = ml->name();
            pay.emfBytes = rg.emfBytes;
            pay.extentHm = rg.extentHm;
            pay.pixelSize = rg.pixelSize;
            ComPtr<IDataObject> dobj;
            if (SUCCEEDED(SciDAVisOle::createGraphObject(pay, IID_PPV_ARGS(&dobj))) && dobj) {
                FORMATETC fe{ CF_DIB, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
                STGMEDIUM sm{};
                if (SUCCEEDED(dobj->GetData(&fe, &sm))) {
                    const auto *bih = static_cast<const BITMAPINFOHEADER *>(GlobalLock(sm.hGlobal));
                    std::cout << "[DUMP117] CF_DIB " << bih->biWidth << "x" << bih->biHeight
                              << " ppm=" << bih->biXPelsPerMeter << " -> "
                              << bih->biWidth * 100000.0 / bih->biXPelsPerMeter << " x "
                              << bih->biHeight * 100000.0 / bih->biYPelsPerMeter
                              << " Hm; EMF extent " << rg.extentHm.cx << " x " << rg.extentHm.cy
                              << " pixelSize " << rg.pixelSize.width() << "x"
                              << rg.pixelSize.height() << "\n";
                    GlobalUnlock(sm.hGlobal);
                    ReleaseStgMedium(&sm);
                }
                FORMATETC fp{ SciDAVisOle::pngClipboardFormat(), nullptr, DVASPECT_CONTENT, -1,
                              TYMED_HGLOBAL };
                if (SUCCEEDED(dobj->GetData(&fp, &sm))) {
                    const QByteArray png(static_cast<const char *>(GlobalLock(sm.hGlobal)),
                                         int(GlobalSize(sm.hGlobal)));
                    GlobalUnlock(sm.hGlobal);
                    ReleaseStgMedium(&sm);
                    const QImage pi = QImage::fromData(png, "PNG");
                    std::cout << "[DUMP117] PNG " << pi.width() << "x" << pi.height()
                              << " dpm=" << pi.dotsPerMeterX() << " -> "
                              << pi.width() * 100000.0 / pi.dotsPerMeterX() << " Hm\n";
                }
            }
        }
    }
}

double meanGray117(const QImage &img)
{
    if (img.isNull())
        return 0.0;
    double sum = 0.0;
    for (int y = 0; y < img.height(); ++y) {
        const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x)
            sum += qGray(l[x]);
    }
    return sum / (double(img.width()) * img.height());
}

bool isReddish117(QRgb p)
{
    return qRed(p) > 150 && qGreen(p) < 110 && qBlue(p) < 110;
}

//! Row (of the middle 60 % of the width) with the most red pixels.
int reddestRow117(const QImage &img, int *countOut = nullptr)
{
    int bestY = -1, best = 0;
    const int x0 = img.width() / 5, x1 = img.width() * 4 / 5;
    for (int y = 0; y < img.height(); ++y) {
        int n = 0;
        for (int x = x0; x < x1; ++x)
            n += isReddish117(img.pixel(x, y)) ? 1 : 0;
        if (n > best) {
            best = n;
            bestY = y;
        }
    }
    if (countOut)
        *countOut = best;
    return bestY;
}

//! Number of red runs (dashes / dots) along row y of the middle 60 % of the width.
int redRuns117(const QImage &img, int y)
{
    int runs = 0;
    bool prev = false;
    for (int x = img.width() / 5; x < img.width() * 4 / 5; ++x) {
        const bool on = isReddish117(img.pixel(x, y));
        if (on && !prev)
            ++runs;
        prev = on;
    }
    return runs;
}

int countEmfRecords117(const QByteArray &emf, const std::function<bool(DWORD)> &pred)
{
    int n = 0;
    const auto *raw = reinterpret_cast<const uchar *>(emf.constData());
    size_t pos = 0;
    while (pos + 8 <= size_t(emf.size())) {
        quint32 type = 0, size = 0;
        std::memcpy(&type, raw + pos, 4);
        std::memcpy(&size, raw + pos + 4, 4);
        if (size < 8 || pos + size > size_t(emf.size()))
            break;
        if (pred(type))
            ++n;
        if (type == EMR_EOF)
            break;
        pos += size;
    }
    return n;
}

struct ClipboardTextBackup117
{
    bool had = false;
    QString text;
    ClipboardTextBackup117()
    {
        if (QClipboard *cb = QApplication::clipboard()) {
            const QMimeData *md = cb->mimeData();
            had = md && md->hasText();
            if (had)
                text = md->text();
        }
    }
    ~ClipboardTextBackup117()
    {
        if (QClipboard *cb = QApplication::clipboard()) {
            if (had)
                cb->setText(text);
            else
                cb->clear();
        }
    }
};

// 117a: translucent fills keep their strength in the EMF+ stream (no gamma-corrected blending)
void run117a(ApplicationWindow *app)
{
    std::cout << "[INFO] 117a: translucent fills in EMF+ (compositing quality)\n";
    {
        QImage img(200, 150, QImage::Format_ARGB32);
        img.fill(QColor(0, 0, 0, 165)); // the histogram's default fill alpha
        const OleRenderedGraph rg = SciDAVisEmf::renderFromImage(img);
        CHECK117(!rg.emfBytes.isEmpty(), "117a: renderFromImage gave no EMF");
        const QImage plus = playEmfPlus117(rg.emfBytes, QSize(200, 150),
                                           Gdiplus::CompositingQualityHighQuality);
        const int g = qGray(plus.pixel(100, 75));
        std::cout << "[INFO] 117a: alpha-165 black over white = " << g << " (expected ~90)\n";
        CHECK117(std::abs(g - 90) <= 10,
                 "117a: alpha-165 black over white played back as " << g
                         << " instead of ~90 (gamma-corrected compositing recorded in EMF+)");
        int gammaRecords = 0;
        forEachEmfPlusRecord117(rg.emfBytes, [&](quint16 t, quint16 f, const uchar *, quint32) {
            const int q = f & 0xFF;
            if (t == 0x4024 && (q == Gdiplus::CompositingQualityHighQuality
                                || q == Gdiplus::CompositingQualityGammaCorrected))
                ++gammaRecords;
        });
        CHECK117(gammaRecords == 0, "117a: EMF+ stream sets gamma-corrected compositing");
    }
    {
        Table *t = app->newTable(QStringLiteral("Hist117a"), 120, 1);
        for (int r = 0; r < 120; ++r)
            t->setCell(r, 0, double((r * 37) % 100) / 10.0);
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(0), Graph::Histogram);
        CHECK117(ml != nullptr, "117a: histogram graph");
        if (ml) {
            QApplication::processEvents();
            const Rendered117 r = render117(ml);
            const double diff = blockDiff117(r.ref, r.plus);
            const double mRef = meanGray117(r.ref), mPlus = meanGray117(r.plus);
            std::cout << "[INFO] 117a: histogram block diff " << diff << ", mean grey ref "
                      << mRef << " / EMF+ " << mPlus << "\n";
            CHECK117(diff < 0.03, "117a: histogram EMF+ differs from the screen drawing in "
                                          << diff * 100 << " % of the blocks");
            CHECK117(std::fabs(mRef - mPlus) < 2.0,
                     "117a: histogram EMF+ mean grey " << mPlus << " vs screen " << mRef);
        }
    }
}

// 117b: dashed / dotted lines keep Qt's pattern (and the cap's extension) in the EMF
void run117b(ApplicationWindow *app)
{
    std::cout << "[INFO] 117b: dash patterns and caps\n";
    Table *t = app->newTable(QStringLiteral("Dash117b"), 2, 2);
    t->setCell(0, 0, 0.0);
    t->setCell(1, 0, 10.0);
    t->setCell(0, 1, 1.0);
    t->setCell(1, 1, 1.0);
    MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK117(g && g->curve(0), "117b: line graph");
    if (!g || !g->curve(0))
        return;
    g->setScale(QwtPlot::yLeft, 0.0, 2.0);
    struct Case
    {
        Qt::PenStyle style;
        Qt::PenCapStyle cap;
        const char *name;
    };
    const Case cases[] = { { Qt::DotLine, Qt::FlatCap, "dot/flat" },
                           { Qt::DotLine, Qt::SquareCap, "dot/square" },
                           { Qt::DashLine, Qt::FlatCap, "dash/flat" },
                           { Qt::DashDotLine, Qt::SquareCap, "dashdot/square" },
                           { Qt::DotLine, Qt::RoundCap, "dot/round" } };
    for (const Case &c : cases) {
        g->curve(0)->setPen(QPen(QColor(220, 0, 0), 4.0, c.style, c.cap));
        g->replot();
        QApplication::processEvents();
        const Rendered117 r = render117(ml);
        int nRef = 0, nPlus = 0;
        const int yRef = reddestRow117(r.ref, &nRef);
        const int yPlus = reddestRow117(r.plus, &nPlus);
        const int runsRef = yRef >= 0 ? redRuns117(r.ref, yRef) : 0;
        const int runsPlus = yPlus >= 0 ? redRuns117(r.plus, yPlus) : 0;
        std::cout << "[INFO] 117b: " << c.name << " runs ref=" << runsRef << " EMF+=" << runsPlus
                  << ", red pixels ref=" << nRef << " EMF+=" << nPlus << "\n";
        CHECK117(runsRef > 5, "117b: " << c.name << ": no dashes found in the screen drawing");
        CHECK117(std::abs(runsPlus - runsRef) <= std::max(2, runsRef / 10),
                 "117b: " << c.name << ": EMF+ has " << runsPlus << " dashes, screen " << runsRef);
        CHECK117(std::abs(nPlus - nRef) <= std::max(20, nRef / 8),
                 "117b: " << c.name << ": EMF+ ink " << nPlus << " px, screen " << nRef);
    }
}

// 117c: hatched fills are vector lines with a crisp outline (not a 96 dpi emulation bitmap)
void run117c(ApplicationWindow *app)
{
    std::cout << "[INFO] 117c: hatched bar fills\n";
    Table *t = app->newTable(QStringLiteral("Hatch117c"), 6, 2);
    for (int r = 0; r < 6; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double((r % 3) + 2));
    }
    MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::VerticalBars);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK117(g != nullptr, "117c: bar graph");
    if (!g)
        return;
    // Solid bars first: whatever pictures the graph has besides the fill are the baseline.
    int baseBitmaps = -1, basePlusImages = -1;
    const Qt::BrushStyle styles[] = { Qt::SolidPattern, Qt::BDiagPattern, Qt::CrossPattern,
                                      Qt::DiagCrossPattern };
    for (Qt::BrushStyle bs : styles) {
        g->setCurveBrush(0, QBrush(QColor(0, 0, 200), bs));
        g->replot();
        QApplication::processEvents();
        const Rendered117 r = render117(ml);
        const int bitmaps = countEmfRecords117(r.rg.emfBytes, [](DWORD type) {
            return type == EMR_ALPHABLEND || type == EMR_STRETCHDIBITS || type == EMR_BITBLT
                    || type == EMR_STRETCHBLT || type == EMR_SETDIBITSTODEVICE;
        });
        int plusImages = 0;
        forEachEmfPlusRecord117(r.rg.emfBytes, [&](quint16 t, quint16, const uchar *, quint32) {
            if (t == 0x401A || t == 0x401B) // EmfPlusDrawImage / DrawImagePoints
                ++plusImages;
        });
        const double mRef = meanGray117(r.ref), mPlus = meanGray117(r.plus);
        std::cout << "[INFO] 117c: style " << int(bs) << " emf=" << r.rg.emfBytes.size()
                  << " bytes, bitmap records " << bitmaps << ", EMF+ images " << plusImages
                  << ", mean grey ref " << mRef << " / EMF+ " << mPlus << "\n";
        if (bs == Qt::SolidPattern) {
            baseBitmaps = bitmaps;
            basePlusImages = plusImages;
            continue;
        }
        CHECK117(bitmaps == baseBitmaps && plusImages == basePlusImages,
                 "117c: hatched bars (style " << int(bs) << ") were put into the EMF as bitmaps");
        CHECK117(std::fabs(mRef - mPlus) < 2.5, "117c: hatch darkness (style "
                                                         << int(bs) << ") EMF+ " << mPlus
                                                         << " vs screen " << mRef);
    }
}

// 117d: the CF_DIB of the copied object has the graph's physical size and aspect ratio
void run117d(ApplicationWindow *app)
{
    std::cout << "[INFO] 117d: CF_DIB of the OLE data object\n";
    Table *t = app->newTable(QStringLiteral("Dib117d"), 10, 2);
    for (int r = 0; r < 10; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r * r));
    }
    MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
    CHECK117(ml != nullptr, "117d: graph");
    if (!ml)
        return;
    const OleRenderedGraph rg = SciDAVisEmf::renderMultiLayer(ml, nullptr, false);
    SciDAVisOle::OleGraphPayload pay;
    pay.projectBytes =
            SciDAVisOle::buildEmbeddedProjectBytes(app, ml, SciDAVisOle::EmbedScope::GraphOnly);
    pay.targetWindow = ml->name();
    pay.emfBytes = rg.emfBytes;
    pay.extentHm = rg.extentHm;
    pay.pixelSize = rg.pixelSize;
    ComPtr<IDataObject> dobj;
    CHECK117(SUCCEEDED(SciDAVisOle::createGraphObject(pay, IID_PPV_ARGS(&dobj))) && dobj,
             "117d: createGraphObject");
    if (!dobj)
        return;
    FORMATETC fe{ CF_DIB, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM sm{};
    CHECK117(SUCCEEDED(dobj->GetData(&fe, &sm)), "117d: GetData(CF_DIB)");
    if (sm.tymed != TYMED_HGLOBAL || !sm.hGlobal)
        return;
    const QByteArray dib(static_cast<const char *>(GlobalLock(sm.hGlobal)),
                         int(GlobalSize(sm.hGlobal)));
    GlobalUnlock(sm.hGlobal);
    ReleaseStgMedium(&sm);
    BITMAPINFOHEADER bih{};
    if (dib.size() >= int(sizeof(bih)))
        std::memcpy(&bih, dib.constData(), sizeof(bih));
    const double wHm = bih.biXPelsPerMeter > 0 ? bih.biWidth * 100000.0 / bih.biXPelsPerMeter : 0;
    const double hHm =
            bih.biYPelsPerMeter > 0 ? std::abs(bih.biHeight) * 100000.0 / bih.biYPelsPerMeter : 0;
    std::cout << "[INFO] 117d: CF_DIB " << bih.biWidth << " x " << bih.biHeight << " px at "
              << bih.biXPelsPerMeter << " px/m = " << wHm << " x " << hHm
              << " (0.01 mm); EMF frame " << rg.extentHm.cx << " x " << rg.extentHm.cy << "\n";
    CHECK117(std::fabs(wHm - rg.extentHm.cx) <= 0.01 * rg.extentHm.cx
                     && std::fabs(hHm - rg.extentHm.cy) <= 0.01 * rg.extentHm.cy,
             "117d: CF_DIB states " << wHm << " x " << hHm << " instead of the EMF's "
                                    << rg.extentHm.cx << " x " << rg.extentHm.cy);
    const QImage img = dibToImage117(dib);
    CHECK117(!img.isNull() && meanGray117(img) < 254.0, "117d: CF_DIB is blank");
}

// 117e: a grab of a scaled display (devicePixelRatio 1.5) is copied at its logical size
void run117e()
{
    std::cout << "[INFO] 117e: devicePixelRatio of a copied 3D grab\n";
    QImage img(300, 210, QImage::Format_RGB32);
    img.fill(QColor(0, 0, 255));
    img.setDevicePixelRatio(1.5);
    const OleRenderedGraph rg = SciDAVisEmf::renderFromImage(img);
    const LONG expectW = std::lround(200.0 / 96.0 * 2540.0);
    const LONG expectH = std::lround(140.0 / 96.0 * 2540.0);
    std::cout << "[INFO] 117e: extent " << rg.extentHm.cx << " x " << rg.extentHm.cy
              << " (expected " << expectW << " x " << expectH << ")\n";
    CHECK117(std::abs(rg.extentHm.cx - expectW) <= 30 && std::abs(rg.extentHm.cy - expectH) <= 30,
             "117e: extent of a devicePixelRatio 1.5 grab is " << rg.extentHm.cx << " x "
                                                               << rg.extentHm.cy);
    const QImage dib = dibToImage117(rg.dibBytes);
    CHECK117(dib.size() == QSize(300, 210), "117e: DIB pixel size");
    if (dib.size() == QSize(300, 210)) {
        const QRgb br = dib.pixel(290, 200);
        CHECK117(qBlue(br) > 200 && qRed(br) < 50,
                 "117e: DIB corner is not blue (the image was drawn at 2/3 of its size)");
    }
    BITMAPINFOHEADER bih{};
    if (rg.dibBytes.size() >= int(sizeof(bih)))
        std::memcpy(&bih, rg.dibBytes.constData(), sizeof(bih));
    CHECK117(std::abs(bih.biXPelsPerMeter - 5669) <= 3,
             "117e: DIB resolution " << bih.biXPelsPerMeter << " px/m, expected 5669");
}

// 117f: static fallback on the real clipboard: EMF, PNG and DIB all state the same size
void run117f(ApplicationWindow *app)
{
    std::cout << "[INFO] 117f: static clipboard fallback (EMF + PNG + DIB)\n";
    Table *t = app->newTable(QStringLiteral("Clip117f"), 8, 2);
    for (int r = 0; r < 8; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(8 - r));
    }
    MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(1), Graph::VerticalBars);
    if (!ml)
        return;
    ClipboardTextBackup117 backup;
    const QVariant prevForce = qApp->property("torigraph_test_force_ole_copy_failure");
    qApp->setProperty("torigraph_test_force_ole_copy_failure", true);
    const SciDAVisOle::OleCopyResult res = SciDAVisOle::copyGraphForPowerPoint(app, ml, nullptr);
    qApp->setProperty("torigraph_test_force_ole_copy_failure", prevForce);
    CHECK117(!res.ok && res.staticFallbackOnClipboard, "117f: static fallback not placed");
    if (!res.staticFallbackOnClipboard)
        return;
    bool opened = false;
    for (int i = 0; i < 40 && !opened; ++i) {
        opened = OpenClipboard(nullptr) != FALSE;
        if (!opened)
            Sleep(25);
    }
    CHECK117(opened, "117f: OpenClipboard");
    if (!opened)
        return;
    double emfW = 0, emfH = 0, dibW = 0, dibH = 0, pngW = 0, pngH = 0;
    if (HENHMETAFILE h = static_cast<HENHMETAFILE>(GetClipboardData(CF_ENHMETAFILE))) {
        ENHMETAHEADER hdr{};
        if (GetEnhMetaFileHeader(h, sizeof(hdr), &hdr)) {
            emfW = hdr.rclFrame.right - hdr.rclFrame.left;
            emfH = hdr.rclFrame.bottom - hdr.rclFrame.top;
        }
    }
    if (HGLOBAL h = GetClipboardData(CF_DIB)) {
        if (const auto *bih = static_cast<const BITMAPINFOHEADER *>(GlobalLock(h))) {
            if (bih->biXPelsPerMeter > 0 && bih->biYPelsPerMeter > 0) {
                dibW = bih->biWidth * 100000.0 / bih->biXPelsPerMeter;
                dibH = std::abs(bih->biHeight) * 100000.0 / bih->biYPelsPerMeter;
            }
            GlobalUnlock(h);
        }
    }
    if (HGLOBAL h = GetClipboardData(SciDAVisOle::pngClipboardFormat())) {
        const QByteArray png(static_cast<const char *>(GlobalLock(h)), int(GlobalSize(h)));
        GlobalUnlock(h);
        const QImage pi = QImage::fromData(png, "PNG");
        if (!pi.isNull() && pi.dotsPerMeterX() > 0 && pi.dotsPerMeterY() > 0) {
            pngW = pi.width() * 100000.0 / pi.dotsPerMeterX();
            pngH = pi.height() * 100000.0 / pi.dotsPerMeterY();
        }
    }
    CloseClipboard();
    std::cout << "[INFO] 117f: EMF " << emfW << " x " << emfH << ", PNG " << pngW << " x " << pngH
              << ", DIB " << dibW << " x " << dibH << " (0.01 mm)\n";
    CHECK117(emfW > 1000 && emfH > 1000, "117f: no CF_ENHMETAFILE on the clipboard");
    CHECK117(std::fabs(pngW - emfW) <= 0.01 * emfW && std::fabs(pngH - emfH) <= 0.01 * emfH,
             "117f: PNG size differs from the EMF frame");
    CHECK117(std::fabs(dibW - emfW) <= 0.01 * emfW && std::fabs(dibH - emfH) <= 0.01 * emfH,
             "117f: DIB size differs from the EMF frame");
}

// 117g: repeated copies do not leak GDI / USER handles
void run117g(ApplicationWindow *app)
{
    std::cout << "[INFO] 117g: GDI handles over repeated renders\n";
    Table *t = app->newTable(QStringLiteral("Leak117g"), 40, 1);
    for (int r = 0; r < 40; ++r)
        t->setCell(r, 0, double((r * 7) % 13));
    MultiLayer *ml = app->multilayerPlot(t, QStringList() << t->colName(0), Graph::Histogram);
    if (!ml)
        return;
    if (Graph *g = ml->activeGraph())
        g->setCurveBrush(0, QBrush(QColor(0, 0, 0, 120), Qt::FDiagPattern));
    (void)SciDAVisEmf::renderMultiLayer(ml, nullptr, true); // warm-up (font caches, GDI+)
    const DWORD gdi0 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD usr0 = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    for (int i = 0; i < 10; ++i) {
        const OleRenderedGraph rg = SciDAVisEmf::renderMultiLayer(ml, nullptr, i % 2 == 0);
        (void)SciDAVisOle::renderEmfToPng(rg.emfBytes, rg.extentHm);
        (void)playEmfGdi117(rg.emfBytes, QSize(300, 300));
    }
    const DWORD gdi1 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD usr1 = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    std::cout << "[INFO] 117g: GDI " << gdi0 << " -> " << gdi1 << ", USER " << usr0 << " -> "
              << usr1 << "\n";
    CHECK117(gdi1 <= gdi0 + 4 && usr1 <= usr0 + 4, "117g: GDI/USER handles grew");
}

#endif // Q_OS_WIN

} // namespace

int runSuite117ClipboardEmfRegressions(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g117Failures = 0;
    std::cout << "\n=== Suite 117: Copy-for-PowerPoint clipboard payload & EMF drawing ===\n";
#ifdef Q_OS_WIN
    {
        AppWinGuard117 app(new ApplicationWindow());
        app->setHeadlessMode(true);
        run117a(app);
        run117b(app);
        run117c(app);
        run117d(app);
        run117e();
        run117f(app);
        run117g(app);
    }
    const QString dumpDir = qEnvironmentVariable("TG117_DUMP");
    if (!dumpDir.isEmpty()) {
        AppWinGuard117 app(new ApplicationWindow());
        app->setHeadlessMode(true);
        exploreDump117(app, dumpDir);
    }
#endif
    if (g117Failures == 0)
        std::cout << "[PASS] Suite 117\n";
    return g117Failures;
}

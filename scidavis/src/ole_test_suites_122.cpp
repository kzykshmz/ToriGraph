#include "ole_test_common.h"

#include <QCheckBox>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <QUndoStack>

#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

// =============================================================================
// Suite 122: data points in front of the axes (Graph::setDataInFront, "データ点を軸より手前に描画")
//   A symbol sitting on the frame (x = axis minimum) was drawn under the frame line and, on
//   screen, cut in half by the canvas border. With the option on (default for new layers) it is
//   drawn whole and on top of the frame line / inward ticks, on screen, in the PNG raster and in
//   the EMF / DIB of "Copy for PowerPoint"; with it off the drawing is as before.
//   122a new layers are on; screen / page raster / EMF (GDI playback) / DIB: the symbol covers
//        the frame line and sticks out of it (on), the frame stays on top (off); linear, inverted
//        X (point on the right frame), log Y (point on the bottom frame), curve on the right Y
//        axis, error bars, area plot
//   122b a translucent edge symbol is painted once (same colour as an inner symbol), on screen
//        (canvas + overlay) and in the export
//   122c save / reopen keeps the per-layer setting (<ToriDataInFront val=.../>); a project saved
//        before the setting existed opens with it off (drawn as it was saved)
//   122d "Plot Details" layer page check box: apply switches it, one Undo restores it
//   TG122_DUMP=<folder> additionally writes the 122a pictures there.
// =============================================================================

namespace {

int g122Failures = 0;

#define CHECK122(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g122Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard122
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard122()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard122()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard122
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard122(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            MultiLayer::setNewGraphStylePresetId(QString());
            w->resize(1280, 860);
            w->show();
            QApplication::processEvents();
        }
    }
    ~AppWinGuard122()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppWinGuard122(const AppWinGuard122 &) = delete;
    AppWinGuard122 &operator=(const AppWinGuard122 &) = delete;
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

// ---- pixel helpers ----------------------------------------------------------------------------

bool isRed122(QRgb c)
{
    return qRed(c) > 180 && qGreen(c) < 90 && qBlue(c) < 90;
}

bool isDark122(QRgb c)
{
    return qRed(c) < 100 && qGreen(c) < 100 && qBlue(c) < 100;
}

int colorDist122(QRgb a, QRgb b)
{
    return std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b))
            + std::abs(qBlue(a) - qBlue(b));
}

//! The frame found in an image: the dark lines covering a large part of a column / row.
struct Frame122
{
    bool ok = false;
    int l0 = 0, l1 = 0; // left frame columns (outer .. inner)
    int r0 = 0, r1 = 0; // right frame columns (inner .. outer)
    int t0 = 0, t1 = 0; // top frame rows (outer .. inner)
    int b0 = 0, b1 = 0; // bottom frame rows (inner .. outer)
    int xc() const { return (l0 + r1) / 2; }
    int yc() const { return (t0 + b1) / 2; }
    int unit() const { return qMax(1, (l1 - l0 + 1) / 2); }
};

Frame122 findFrame122(const QImage &img)
{
    Frame122 f;
    const int w = img.width(), h = img.height();
    if (w < 40 || h < 40)
        return f;
    QVector<int> col(w, 0), row(h, 0);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            if (isDark122(line[x])) {
                ++col[x];
                ++row[y];
            }
        }
    }
    int maxCol = 0, maxRow = 0;
    for (int v : col)
        maxCol = qMax(maxCol, v);
    for (int v : row)
        maxRow = qMax(maxRow, v);
    // Frame lines are the longest dark runs; tick labels and titles reach much less.
    const int colThr = qMax(20, int(0.7 * maxCol));
    const int rowThr = qMax(20, int(0.7 * maxRow));
    int L = -1, R = -1, T = -1, B = -1;
    for (int x = 0; x < w; ++x)
        if (col[x] >= colThr) {
            if (L < 0)
                L = x;
            R = x;
        }
    for (int y = 0; y < h; ++y)
        if (row[y] >= rowThr) {
            if (T < 0)
                T = y;
            B = y;
        }
    if (L < 0 || R - L < 20 || T < 0 || B - T < 20)
        return f;
    f.l0 = L;
    f.l1 = L;
    while (f.l1 + 1 < w && col[f.l1 + 1] >= colThr)
        ++f.l1;
    f.r1 = R;
    f.r0 = R;
    while (f.r0 - 1 > f.l1 && col[f.r0 - 1] >= colThr)
        --f.r0;
    f.t0 = T;
    f.t1 = T;
    while (f.t1 + 1 < h && row[f.t1 + 1] >= rowThr)
        ++f.t1;
    f.b1 = B;
    f.b0 = B;
    while (f.b0 - 1 > f.t1 && row[f.b0 - 1] >= rowThr)
        --f.b0;
    f.ok = true;
    return f;
}

enum class Side122 { Left, Right, Bottom };

//! Fraction of the frame line pixels under the edge symbol centre that are red, and whether
//! the symbol sticks out of the frame (red just outside of it).
struct EdgeProbe122
{
    bool frameOk = false;
    double frameRedFrac = 0.0;
    bool outsideRed = false;
    QString str() const
    {
        return QString("frame found %1, red on frame line %2 %, red outside %3")
                .arg(frameOk ? "yes" : "no")
                .arg(int(std::lround(100.0 * frameRedFrac)))
                .arg(outsideRed ? "yes" : "no");
    }
};

QImage flattenOnWhite122(const QImage &src)
{
    if (src.isNull())
        return src;
    if (!src.hasAlphaChannel())
        return src.format() == QImage::Format_RGB32 ? src
                                                    : src.convertToFormat(QImage::Format_RGB32);
    QImage out(src.size(), QImage::Format_RGB32);
    out.fill(Qt::white);
    QPainter p(&out);
    p.drawImage(0, 0, src);
    p.end();
    return out;
}

EdgeProbe122 probeEdge122(const QImage &src, Side122 side)
{
    EdgeProbe122 p;
    const QImage img = flattenOnWhite122(src);
    const Frame122 f = findFrame122(img);
    p.frameOk = f.ok;
    if (!f.ok)
        return p;
    const int u = f.unit();
    int n = 0, red = 0;
    QPoint out;
    switch (side) {
    case Side122::Left:
        for (int x = f.l0; x <= f.l1; ++x, ++n)
            red += isRed122(img.pixel(x, f.yc())) ? 1 : 0;
        out = QPoint(f.l0 - 2 * u, f.yc());
        break;
    case Side122::Right:
        for (int x = f.r0; x <= f.r1; ++x, ++n)
            red += isRed122(img.pixel(x, f.yc())) ? 1 : 0;
        out = QPoint(f.r1 + 2 * u, f.yc());
        break;
    case Side122::Bottom:
        for (int y = f.b0; y <= f.b1; ++y, ++n)
            red += isRed122(img.pixel(f.xc(), y)) ? 1 : 0;
        out = QPoint(f.xc(), f.b1 + 2 * u);
        break;
    }
    p.frameRedFrac = n > 0 ? double(red) / double(n) : 0.0;
    p.outsideRed = img.rect().contains(out) && isRed122(img.pixel(out));
    return p;
}

#ifdef Q_OS_WIN
QImage dibToImage122(const QByteArray &dib)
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
    const char *srcBits = dib.constData() + bih.biSize;
    for (int y = 0; y < h; ++y) {
        const int sy = bottomUp ? (h - 1 - y) : y;
        std::memcpy(img.scanLine(y), srcBits + sy * stride, size_t(stride));
    }
    return img;
}

QImage playEmfGdi122(const QByteArray &emf, const QSize &sz)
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
#endif

// ---- graphs -----------------------------------------------------------------------------------

enum class Variant122 { Linear, InvertedX, LogY, RightY, ErrorBars, Area };

const char *variantName122(Variant122 v)
{
    switch (v) {
    case Variant122::Linear:
        return "linear";
    case Variant122::InvertedX:
        return "inverted X";
    case Variant122::LogY:
        return "log Y";
    case Variant122::RightY:
        return "right Y axis";
    case Variant122::ErrorBars:
        return "error bars";
    case Variant122::Area:
        return "area";
    }
    return "?";
}

void setSymbol122(Graph *g, const QColor &fill, const QPen &pen, int size = 15)
{
    for (int i = 0; i < g->curves(); ++i) {
        QwtPlotCurve *c = g->curve(i);
        if (!c || dynamic_cast<QwtErrorPlotCurve *>(c))
            continue;
        QwtSymbol s(QwtSymbol::Ellipse, QBrush(fill), pen, QSize(size, size));
        c->setSymbol(s);
    }
}

//! Points (0, mid) on the left frame (right frame when X is inverted), (5, mid) in the middle
//! and (5, low) on the bottom frame; X 0..10, Y 0..10 (log: 1..100, mid = 10).
MultiLayer *makeGraph122(ApplicationWindow *w, const QString &name, Variant122 v,
                         const QColor &fill = QColor(255, 0, 0),
                         const QPen &pen = QPen(QColor(255, 0, 0), 1.0))
{
    const bool logY = (v == Variant122::LogY);
    const double mid = logY ? 10.0 : 5.0;
    const double low = logY ? 1.0 : 0.0;
    Table *t = w->newTable(name, 3, 3);
    if (!t)
        return nullptr;
    const double xs[3] = { 0.0, 5.0, 5.0 };
    const double ys[3] = { mid, mid, low };
    for (int r = 0; r < 3; ++r) {
        t->setCell(r, 0, xs[r]);
        t->setCell(r, 1, ys[r]);
        t->setCell(r, 2, logY ? 0.5 : 2.0);
    }
    const int style = (v == Variant122::Area) ? Graph::Area : Graph::Scatter;
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), style);
    if (!ml)
        return nullptr;
    w->activateSubWindow(ml);
    ml->resize(620, 520);
    ml->show();
    QApplication::processEvents();
    Graph *g = ml->activeGraph();
    if (!g)
        return ml;
    if (g->hasLegend())
        g->removeLegend();
    if (v == Variant122::ErrorBars)
        g->addErrorBars(t->colName(1), t, t->colName(2), QwtErrorPlotCurve::Vertical, 2, 6,
                        QColor(0, 0, 255));
    setSymbol122(g, fill, pen);
    if (v == Variant122::RightY) {
        g->setCurveAxes(0, QwtPlot::xBottom, QwtPlot::yRight);
        g->setScale(QwtPlot::yRight, 0.0, 10.0, 2.0);
    }
    g->setScale(QwtPlot::xBottom, 0.0, 10.0, 2.0, 5, 1, 0, v == Variant122::InvertedX);
    if (logY)
        g->setScale(QwtPlot::yLeft, 1.0, 100.0, 0.0, 5, 1, 1 /* log10 */);
    else
        g->setScale(QwtPlot::yLeft, 0.0, 10.0, 2.0, 5, 1);
    g->replot();
    QApplication::processEvents();
    return ml;
}

//! What the screen shows of the layer: new layers are transparent (the page colour shows
//! through), so the plot is grabbed through its page widget, not on its own (a lone grab of a
//! transparent widget turns to black in RGB32).
QImage screenImage122(Graph *g)
{
    g->replot();
    QApplication::processEvents();
    Plot *plot = g->plotWidget();
    QWidget *page = g->parentWidget();
    if (!page)
        return plot->grab().toImage().convertToFormat(QImage::Format_RGB32);
    const QRect r(plot->mapTo(page, QPoint(0, 0)), plot->size());
    QImage img = page->grab(r).toImage().convertToFormat(QImage::Format_ARGB32);
    img.setDevicePixelRatio(1.0);
    // Anything still not opaque is shown over the window background (white page).
    QImage out(img.size(), QImage::Format_RGB32);
    out.fill(Qt::white);
    QPainter p(&out);
    p.drawImage(0, 0, img);
    p.end();
    return out;
}

//! The page as the PNG export writes it (96 dpi, opaque).
QImage pageImage122(MultiLayer *ml)
{
    QTemporaryDir tmp;
    const QString fn = tmp.filePath(QStringLiteral("page122.png"));
    if (!tmp.isValid() || !ml->exportImageChecked(fn, -1, false, 96))
        return QImage();
    return flattenOnWhite122(QImage(fn));
}

void checkEdgeVariant122(ApplicationWindow *w, Variant122 v, bool on)
{
    const QString tag = QString("122a %1 / %2").arg(variantName122(v)).arg(on ? "on" : "off");
    MultiLayer *ml = makeGraph122(w, QString("T122a%1%2").arg(int(v)).arg(on ? 1 : 0), v);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK122(g != nullptr, tag.toStdString() << ": graph not created");
    if (!g)
        return;
    CHECK122(g->dataInFront(), tag.toStdString() << ": a new layer is not 'data in front'");
    g->setDataInFront(on);
    const Side122 side = (v == Variant122::InvertedX) ? Side122::Right : Side122::Left;

    struct Img
    {
        const char *what;
        QImage img;
        bool screen;
    };
    QVector<Img> imgs;
    imgs.append({ "screen", screenImage122(g), true });
    imgs.append({ "page raster (PNG export)", pageImage122(ml), false });
#ifdef Q_OS_WIN
    const OleRenderedGraph rg = SciDAVisEmf::renderMultiLayer(ml, nullptr, true);
    const QImage dib = dibToImage122(rg.dibBytes);
    imgs.append({ "OLE DIB", dib, false });
    if (!dib.isNull())
        imgs.append({ "OLE EMF (GDI playback)", playEmfGdi122(rg.emfBytes, dib.size()), false });
#endif

    const QString dumpDir = qEnvironmentVariable("TG122_DUMP");
    for (const Img &im : imgs) {
        CHECK122(!im.img.isNull(), tag.toStdString() << " " << im.what << ": no image");
        if (im.img.isNull())
            continue;
        if (!dumpDir.isEmpty())
            im.img.save(QString("%1/%2_%3.png")
                                .arg(dumpDir, QString(tag).replace(QRegularExpression("[^A-Za-z0-9]+"), "_"),
                                     QString(im.what).left(6).replace(' ', '_')));
        const EdgeProbe122 p = probeEdge122(im.img, side);
        const EdgeProbe122 pb = probeEdge122(im.img, Side122::Bottom);
        std::cout << "[INFO] " << tag.toStdString() << " " << im.what << ": side "
                  << p.str().toStdString() << "; bottom " << pb.str().toStdString() << "\n";
        CHECK122(p.frameOk, tag.toStdString() << " " << im.what << ": frame not found");
        if (!p.frameOk)
            continue;
        if (on) {
            CHECK122(p.frameRedFrac > 0.99,
                     tag.toStdString() << " " << im.what
                                       << ": the edge symbol does not cover the frame line ("
                                       << p.str().toStdString() << ")");
            CHECK122(p.outsideRed, tag.toStdString()
                             << " " << im.what << ": the edge symbol is cut at the frame ("
                             << p.str().toStdString() << ")");
            CHECK122(pb.frameRedFrac > 0.99 && pb.outsideRed,
                     tag.toStdString() << " " << im.what
                                       << ": the symbol on the bottom frame is not in front ("
                                       << pb.str().toStdString() << ")");
        } else {
            CHECK122(p.frameRedFrac < 0.01,
                     tag.toStdString() << " " << im.what
                                       << ": with the option off the frame must stay on top ("
                                       << p.str().toStdString() << ")");
            if (im.screen)
                CHECK122(!p.outsideRed,
                         tag.toStdString() << " " << im.what
                                           << ": with the option off the screen cuts the symbol "
                                              "at the canvas as before ("
                                           << p.str().toStdString() << ")");
        }
        if (v == Variant122::ErrorBars) {
            // The error bars are still drawn (blue pixels above the middle symbol).
            const QImage img = flattenOnWhite122(im.img);
            const Frame122 f = findFrame122(img);
            int blue = 0;
            for (int y = f.t1 + 2; y < f.yc() - 9 * f.unit(); ++y) {
                const QRgb c = img.pixel(f.xc(), y);
                if (qBlue(c) > 180 && qRed(c) < 90 && qGreen(c) < 90)
                    ++blue;
            }
            CHECK122(blue > 3, tag.toStdString() << " " << im.what << ": error bar missing");
        }
    }
    ml->askOnCloseEvent(false);
    ml->close();
    QApplication::processEvents();
}

QString readFile122(const QString &fn)
{
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}

bool writeFile122(const QString &fn, const QString &text)
{
    QFile f(fn);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(text.toUtf8()) >= 0;
}

MultiLayer *findGraphWindow122(ApplicationWindow *w, const QString &name)
{
    for (MyWidget *mw : w->windowsList())
        if (auto *ml = qobject_cast<MultiLayer *>(mw))
            if (ml->name() == name)
                return ml;
    return nullptr;
}

} // namespace

int runSuite122DataPointsInFrontOfAxes(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 122: data points in front of the axes...\n";
    g122Failures = 0;
    NonInteractiveGuard122 niGuard;

    // -------------------------------------------------------------------------
    // 122a: edge symbols on screen / raster / EMF, on and off, several axis kinds
    // -------------------------------------------------------------------------
    {
        AppWinGuard122 w(new ApplicationWindow());
        // A layer made without the new-graph preferences gets the option on as well.
        {
            MultiLayer *ml = w->multilayerPlot(QStringLiteral("Empty122"));
            Graph *g = ml ? ml->addLayer() : nullptr;
            CHECK122(g && g->dataInFront(), "122a: Graph() default is not 'data in front'");
            if (ml) {
                ml->askOnCloseEvent(false);
                ml->close();
            }
        }
        CHECK122(w->dataInFront2DPlots,
                 "122a: the default for new layers (settings /DataInFront) is off");
        for (Variant122 v : { Variant122::Linear, Variant122::InvertedX, Variant122::LogY,
                              Variant122::RightY, Variant122::ErrorBars, Variant122::Area }) {
            checkEdgeVariant122(w, v, true);
            checkEdgeVariant122(w, v, false);
        }
    }

    // -------------------------------------------------------------------------
    // 122b: a translucent edge symbol is painted once
    // -------------------------------------------------------------------------
    {
        AppWinGuard122 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph122(w, QStringLiteral("T122b"), Variant122::Linear,
                                      QColor(255, 0, 0, 110), QPen(Qt::NoPen));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK122(g && g->dataInFront(), "122b: graph not created / not 'data in front'");
        if (g) {
            const QImage imgs[2] = { screenImage122(g), pageImage122(ml) };
            const char *what[2] = { "screen", "page raster" };
            for (int k = 0; k < 2; ++k) {
                const QImage &img = imgs[k];
                const Frame122 f = findFrame122(img);
                CHECK122(f.ok, "122b " << what[k] << ": frame not found");
                if (!f.ok)
                    continue;
                const int u = f.unit();
                // Inside the canvas, off the frame line and the ticks at the symbol's centre row.
                const QRgb edgeIn = img.pixel(f.l1 + 3 * u, f.yc() + 3 * u);
                const QRgb edgeOut = img.pixel(f.l0 - 2 * u, f.yc() + 3 * u);
                const QRgb inner = img.pixel(f.xc() + 3 * u, f.yc() + 3 * u);
                std::cout << "[INFO] 122b " << what[k] << ": edge symbol inside "
                          << QColor(edgeIn).name().toStdString() << ", outside "
                          << QColor(edgeOut).name().toStdString() << ", inner symbol "
                          << QColor(inner).name().toStdString() << "\n";
                CHECK122(qGreen(inner) < 230 && qRed(inner) > 200,
                         "122b " << what[k] << ": inner symbol not found");
                CHECK122(colorDist122(edgeIn, inner) <= 24,
                         "122b " << what[k] << ": the edge symbol is painted twice ("
                                 << QColor(edgeIn).name().toStdString() << " vs inner "
                                 << QColor(inner).name().toStdString() << ")");
                CHECK122(colorDist122(edgeOut, inner) <= 24,
                         "122b " << what[k] << ": the part outside the frame differs ("
                                 << QColor(edgeOut).name().toStdString() << " vs inner "
                                 << QColor(inner).name().toStdString() << ")");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 122c: save / reopen; old projects (no tag) open with the option off
    // -------------------------------------------------------------------------
    {
        QTemporaryDir tmp;
        CHECK_COND(tmp.isValid(), "122c: temporary folder");
        const QString prj = tmp.filePath(QStringLiteral("front_122.sciprj"));
        const QString prjOld = tmp.filePath(QStringLiteral("front_122_old.sciprj"));
        {
            AppWinGuard122 w(new ApplicationWindow());
            MultiLayer *mlOn = makeGraph122(w, QStringLiteral("T122cOn"), Variant122::Linear);
            MultiLayer *mlOff = makeGraph122(w, QStringLiteral("T122cOff"), Variant122::Linear);
            CHECK122(mlOn && mlOff && mlOn->activeGraph() && mlOff->activeGraph(),
                     "122c: graphs not created");
            if (mlOn && mlOff && mlOn->activeGraph() && mlOff->activeGraph()) {
                mlOn->setName(QStringLiteral("G122On"));
                mlOff->setName(QStringLiteral("G122Off"));
                mlOff->activeGraph()->setDataInFront(false);
                // A second layer in the "on" window keeps its own setting.
                Graph *g2 = mlOn->addLayer(40, 40, 200, 160);
                if (g2)
                    g2->setDataInFront(false);
                CHECK_COND(w->saveFolder(w->projectFolder(), prj), "122c: saving the project failed");
            }
        }
        const QString text = readFile122(prj);
        CHECK122(text.contains(QStringLiteral("<ToriDataInFront val=\"1\"/>"))
                         && text.contains(QStringLiteral("<ToriDataInFront val=\"0\"/>")),
                 "122c: the project does not store <ToriDataInFront>");
        {
            AppWinGuard122 rd(new ApplicationWindow());
            CHECK_COND(rd->loadProject(prj), "122c: reopening the project failed");
            QApplication::processEvents();
            MultiLayer *mlOn = findGraphWindow122(rd, QStringLiteral("G122On"));
            MultiLayer *mlOff = findGraphWindow122(rd, QStringLiteral("G122Off"));
            CHECK122(mlOn && mlOff, "122c: graph windows missing after reopening");
            if (mlOn && mlOff) {
                const QList<Graph *> onLayers = mlOn->layersList();
                CHECK122(onLayers.size() == 2 && onLayers[0]->dataInFront()
                                 && !onLayers[1]->dataInFront(),
                         "122c: per-layer setting of G122On not restored");
                CHECK122(mlOff->activeGraph() && !mlOff->activeGraph()->dataInFront(),
                         "122c: 'off' not restored");
                // The reopened graph draws the same way (screen).
                if (Graph *g = onLayers.value(0)) {
                    rd->activateSubWindow(mlOn);
                    QApplication::processEvents();
                    const EdgeProbe122 p = probeEdge122(screenImage122(g), Side122::Left);
                    CHECK122(p.frameRedFrac > 0.99 && p.outsideRed,
                             "122c: reopened layer not drawn in front (" << p.str().toStdString()
                                                                         << ")");
                }
            }
        }
        // A project written before the setting existed.
        QString old = text;
        old.remove(QRegularExpression(QStringLiteral("[^\\n]*<ToriDataInFront[^\\n]*\\n")));
        CHECK122(!old.contains(QStringLiteral("ToriDataInFront")), "122c: tag not removed");
        CHECK_COND(writeFile122(prjOld, old), "122c: writing the old project failed");
        {
            AppWinGuard122 rd(new ApplicationWindow());
            CHECK_COND(rd->loadProject(prjOld), "122c: opening the old project failed");
            QApplication::processEvents();
            MultiLayer *mlOn = findGraphWindow122(rd, QStringLiteral("G122On"));
            CHECK122(mlOn && !mlOn->layersList().isEmpty(), "122c: old project graph missing");
            if (mlOn && !mlOn->layersList().isEmpty()) {
                Graph *g = mlOn->layersList().first();
                CHECK122(!g->dataInFront(),
                         "122c: a project without the setting must open with it off");
                rd->activateSubWindow(mlOn);
                QApplication::processEvents();
                const EdgeProbe122 p = probeEdge122(screenImage122(g), Side122::Left);
                CHECK122(p.frameOk && p.frameRedFrac < 0.01,
                         "122c: old project not drawn as before (" << p.str().toStdString()
                                                                   << ")");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 122d: "Plot Details" layer page check box, one Undo step
    // -------------------------------------------------------------------------
    {
        AppWinGuard122 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph122(w, QStringLiteral("T122d"), Variant122::Linear);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK122(g && ml->undoStack(), "122d: graph / undo stack missing");
        if (g && ml->undoStack()) {
            {
                PlotDialog pd(true, w);
                pd.setMultiLayer(ml);
                QCheckBox *cb = pd.findChild<QCheckBox *>(QStringLiteral("boxDataInFront"));
                CHECK122(cb != nullptr, "122d: check box missing in the layer page");
                if (cb) {
                    CHECK122(cb->isChecked(), "122d: check box does not show the layer state");
                    cb->setChecked(false);
                    const bool invoked = QMetaObject::invokeMethod(&pd, "acceptParams");
                    CHECK122(invoked, "122d: acceptParams not invoked");
                }
            }
            QApplication::processEvents();
            g = ml->activeGraph();
            CHECK122(g && !g->dataInFront(), "122d: apply did not switch the option off");
            w->activateSubWindow(ml);
            w->undo();
            QApplication::processEvents();
            g = ml->activeGraph();
            CHECK122(g && g->dataInFront(), "122d: Undo did not restore the option");
            if (g) {
                const EdgeProbe122 p = probeEdge122(screenImage122(g), Side122::Left);
                CHECK122(p.frameRedFrac > 0.99 && p.outsideRed,
                         "122d: after Undo the symbol is not in front (" << p.str().toStdString()
                                                                         << ")");
            }
        }
    }

    if (g122Failures == 0)
        std::cout << "[PASS] Suite 122: data points in front of the axes\n";
    else
        std::cerr << "[FAIL] Suite 122: " << g122Failures << " check(s) failed\n";
    return g122Failures == 0 ? 0 : 1;
}

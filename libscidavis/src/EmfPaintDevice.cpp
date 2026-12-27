#include "EmfPaintDevice.h"

#ifdef Q_OS_WIN

#include "MultiLayer.h"
#include "Graph.h"
#include "Plot.h"

#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSignalBlocker>
#include <QSizeF>
#include <QTextItem>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

using std::max;
using std::min;
#include <objidl.h>
#include <gdiplus.h>

namespace {

bool ensureGdiplusStarted()
{
    static std::once_flag s_once;
    static bool s_ok = false;
    static ULONG_PTR s_token = 0;
    std::call_once(s_once, []() {
        Gdiplus::GdiplusStartupInput input;
        s_ok = (Gdiplus::GdiplusStartup(&s_token, &input, nullptr) == Gdiplus::Ok);
    });
    return s_ok;
}

class WinGdiEmfPaintEngine : public QPaintEngine
{
public:
    WinGdiEmfPaintEngine(Gdiplus::Graphics *gfx, QSize logicalPx, QSizeF targetPxF, int dpiX,
                         int dpiY)
        : QPaintEngine(QPaintEngine::PrimitiveTransform | QPaintEngine::PainterPaths
                       | QPaintEngine::Antialiasing | QPaintEngine::AlphaBlend
                       | QPaintEngine::ConstantOpacity | QPaintEngine::PaintOutsidePaintEvent
                       // Pattern fills reach drawPath() (fillOpaque()) instead of QPainter
                       // emulating them, which rasterised the whole primitive - the outline
                       // included - at the logical (screen) resolution, so hatched bars pasted
                       // into PowerPoint had blurred 96 dpi edges.
                       | QPaintEngine::PatternBrush | QPaintEngine::PatternTransform
                       // The same for images: without it QPainter resamples a scaled image (heat
                       // map, colour bar, inserted picture) to the logical resolution first.
                       | QPaintEngine::PixmapTransform),
          m_gfx(gfx),
          m_logicalPx(logicalPx),
          m_targetPxF(targetPxF),
          m_dpiX(dpiX),
          m_dpiY(dpiY)
    {
        m_scaleX = (logicalPx.width() > 0) ? (targetPxF.width() / double(logicalPx.width())) : 1.0;
        m_scaleY =
                (logicalPx.height() > 0) ? (targetPxF.height() / double(logicalPx.height())) : 1.0;
    }

    bool begin(QPaintDevice *) override
    {
        if (!m_gfx)
            return false;
        m_hasClip = false;
        m_deviceClipPath = QPainterPath();
        m_opacity = 1.0;
        restoreGdiplusState();
        return true;
    }

    bool end() override
    {
        if (m_gfx)
            m_gfx->ResetClip();
        m_hasClip = false;
        m_deviceClipPath = QPainterPath();
        return true;
    }

    Type type() const override { return QPaintEngine::User; }

    Gdiplus::PointF mapPointF(const QPointF &pt) const
    {
        const QPointF p = m_transform.map(pt);
        return Gdiplus::PointF(static_cast<Gdiplus::REAL>(p.x() * m_scaleX),
                               static_cast<Gdiplus::REAL>(p.y() * m_scaleY));
    }

    QPainterPath mapToDevicePath(const QPainterPath &path, const QTransform &xf) const
    {
        QTransform devXf = xf * QTransform::fromScale(m_scaleX, m_scaleY);
        QPainterPath mapped = devXf.map(path);
        mapped.setFillRule(path.fillRule());
        return mapped;
    }

    static void buildGdiplusPath(const QPainterPath &devPath, Gdiplus::GraphicsPath &outPath,
                                 bool forceCloseSubpaths = false)
    {
        outPath.Reset();
        outPath.SetFillMode(devPath.fillRule() == Qt::WindingFill ? Gdiplus::FillModeWinding
                                                                  : Gdiplus::FillModeAlternate);
        const int count = devPath.elementCount();
        bool hasSubpath = false;
        int subpathSegs = 0;
        Gdiplus::PointF subpathStart(0.0f, 0.0f);
        Gdiplus::PointF curPt(0.0f, 0.0f);

        auto finishSubpath = [&]() {
            if (!hasSubpath)
                return;
            const float dx = curPt.X - subpathStart.X;
            const float dy = curPt.Y - subpathStart.Y;
            if (forceCloseSubpaths || (subpathSegs >= 2 && (dx * dx + dy * dy) <= 1e-4f))
                outPath.CloseFigure();
        };

        for (int i = 0; i < count; ++i) {
            const QPainterPath::Element &el = devPath.elementAt(i);
            if (el.type == QPainterPath::MoveToElement) {
                finishSubpath();
                if (hasSubpath)
                    outPath.StartFigure();
                curPt = Gdiplus::PointF(static_cast<Gdiplus::REAL>(el.x),
                                        static_cast<Gdiplus::REAL>(el.y));
                subpathStart = curPt;
                hasSubpath = true;
                subpathSegs = 0;
            } else if (el.type == QPainterPath::LineToElement) {
                if (!hasSubpath) {
                    subpathStart = curPt;
                    hasSubpath = true;
                }
                const Gdiplus::PointF nextPt(static_cast<Gdiplus::REAL>(el.x),
                                             static_cast<Gdiplus::REAL>(el.y));
                outPath.AddLine(curPt, nextPt);
                curPt = nextPt;
                ++subpathSegs;
            } else if (el.type == QPainterPath::CurveToElement && i + 2 < count) {
                if (!hasSubpath) {
                    subpathStart = curPt;
                    hasSubpath = true;
                }
                const QPainterPath::Element &d1 = devPath.elementAt(i + 1);
                const QPainterPath::Element &d2 = devPath.elementAt(i + 2);
                const Gdiplus::PointF c1(static_cast<Gdiplus::REAL>(el.x),
                                         static_cast<Gdiplus::REAL>(el.y));
                const Gdiplus::PointF c2(static_cast<Gdiplus::REAL>(d1.x),
                                         static_cast<Gdiplus::REAL>(d1.y));
                const Gdiplus::PointF endPt(static_cast<Gdiplus::REAL>(d2.x),
                                            static_cast<Gdiplus::REAL>(d2.y));
                outPath.AddBezier(curPt, c1, c2, endPt);
                curPt = endPt;
                ++subpathSegs;
                i += 2;
            }
        }
        finishSubpath();
    }

    void restoreGdiplusState() const
    {
        if (!m_gfx)
            return;
        m_gfx->SetPageUnit(Gdiplus::UnitPixel);
        m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        m_gfx->SetPixelOffsetMode(Gdiplus::PixelOffsetModeDefault);
        m_gfx->SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        // Not CompositingQualityHighQuality: GDI+ blends that in linear light (gamma corrected),
        // and the setting is recorded into the EMF+ stream, so every translucent fill (the
        // histogram's default alpha-165 bars, area fills, pills) came out much lighter in
        // PowerPoint/Word and in the PNG than on screen, where Qt blends sRGB values directly.
        m_gfx->SetCompositingQuality(Gdiplus::CompositingQualityAssumeLinear);
        m_gfx->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);

        if (m_hasClip && !m_deviceClipPath.isEmpty()) {
            Gdiplus::GraphicsPath clipGp;
            buildGdiplusPath(m_deviceClipPath, clipGp, true);
            m_gfx->SetClip(&clipGp, Gdiplus::CombineModeReplace);
        } else {
            m_gfx->ResetClip();
        }
    }

    double computeDevicePenWidth() const
    {
        double w = m_pen.widthF();
        if (w <= 0.0)
            w = 1.0;
        if (!m_pen.isCosmetic()) {
            const double tScale = std::hypot(m_transform.m11(), m_transform.m12());
            if (tScale > 0.0)
                w *= tScale;
        }
        return std::max(0.5, w * 0.5 * (m_scaleX + m_scaleY));
    }

    void configureGdiplusPen(Gdiplus::Pen &pen, int alpha = 255) const
    {
        const QColor c = m_pen.color();
        const BYTE a = static_cast<BYTE>(std::clamp(alpha, 0, 255));
        pen.SetColor(Gdiplus::Color(a, c.red(), c.green(), c.blue()));
        pen.SetWidth(static_cast<Gdiplus::REAL>(computeDevicePenWidth()));

        Gdiplus::LineCap cap = Gdiplus::LineCapFlat;
        Gdiplus::DashCap dashCap = Gdiplus::DashCapFlat;
        if (m_pen.capStyle() == Qt::RoundCap) {
            cap = Gdiplus::LineCapRound;
            dashCap = Gdiplus::DashCapRound;
        } else if (m_pen.capStyle() == Qt::SquareCap) {
            cap = Gdiplus::LineCapSquare;
        }
        pen.SetLineCap(cap, cap, dashCap);

        if (m_pen.joinStyle() == Qt::RoundJoin) {
            pen.SetLineJoin(Gdiplus::LineJoinRound);
        } else if (m_pen.joinStyle() == Qt::BevelJoin) {
            pen.SetLineJoin(Gdiplus::LineJoinBevel);
        } else {
            pen.SetLineJoin(Gdiplus::LineJoinMiterClipped);
            pen.SetMiterLimit(static_cast<Gdiplus::REAL>(std::max(1.0, m_pen.miterLimit())));
        }

        // Dashed and dotted lines use Qt's own pattern (QPen::dashPattern() also gives it for the
        // predefined styles): GDI+'s DashStyleDash/Dot/... are 3-1 / 1-1 patterns, while Qt draws
        // 4-2 / 1-2, so dotted lines came out about twice as dense as on screen. Qt also strokes
        // every dash with the pen's cap, so a square or round cap makes each dash one pen width
        // longer and each gap one width shorter; GDI+ ends dashes with the (flat or round) dash cap
        // inside the dash length, so the pattern is adjusted by that width here.
        const QVector<qreal> pat =
                (m_pen.style() == Qt::SolidLine || m_pen.style() == Qt::NoPen)
                ? QVector<qreal>()
                : m_pen.dashPattern();
        if (pat.isEmpty()) {
            pen.SetDashStyle(Gdiplus::DashStyleSolid);
        } else {
            const double capExtent = (m_pen.capStyle() == Qt::FlatCap) ? 0.0 : 1.0;
            std::vector<Gdiplus::REAL> dashes;
            dashes.reserve(static_cast<size_t>(pat.size()) * 2);
            for (int k = 0; k < pat.size(); ++k) {
                const double seg = double(pat.at(k)) + ((k % 2 == 0) ? capExtent : -capExtent);
                dashes.push_back(static_cast<Gdiplus::REAL>(std::max(0.05, seg)));
            }
            if (dashes.size() % 2 == 1) // as QPen::setDashPattern(): a missing gap is 1
                dashes.push_back(static_cast<Gdiplus::REAL>(std::max(0.05, 1.0 - capExtent)));
            pen.SetDashPattern(dashes.data(), static_cast<INT>(dashes.size()));
            pen.SetDashOffset(static_cast<Gdiplus::REAL>(m_pen.dashOffset()));
        }
    }

    //! Qt::HorPattern ... Qt::DiagCrossPattern: drawn as vector lines (fillHatchVector()).
    bool isHatchBrush() const
    {
        const Qt::BrushStyle s = m_brush.style();
        return s >= Qt::HorPattern && s <= Qt::DiagCrossPattern;
    }

    //! Dense dot patterns and textures: drawn as a supersampled raster tile. Qt scales patterns
    //! with the painter's transform, which GDI+ hatch brushes (fixed 8x8 pixels of whatever
    //! device plays the EMF) cannot do. The outline stays a vector stroke either way.
    bool brushNeedsRaster() const
    {
        const Qt::BrushStyle s = m_brush.style();
        return (s >= Qt::Dense1Pattern && s <= Qt::Dense7Pattern) || s == Qt::TexturePattern;
    }

    /*!
     * Fills devPath with the opaque hatch of m_brush as Qt draws it: one pattern pixel wide lines
     * every 8 pattern pixels, in the coordinates of the path (so they scale with the page like
     * on screen), clipped to the path. Returns false when it cannot (the caller rasterises).
     */
    bool fillHatchVector(const QPainterPath &rawPath, const QPainterPath &devPath) const
    {
        const Qt::BrushStyle st = m_brush.style();
        const bool hor = (st == Qt::HorPattern || st == Qt::CrossPattern);
        const bool ver = (st == Qt::VerPattern || st == Qt::CrossPattern);
        const bool bdiag = (st == Qt::BDiagPattern || st == Qt::DiagCrossPattern); // rising
        const bool fdiag = (st == Qt::FDiagPattern || st == Qt::DiagCrossPattern); // falling
        if (!m_gfx || !(hor || ver || bdiag || fdiag))
            return false;
        const QTransform devXf = m_transform * QTransform::fromScale(m_scaleX, m_scaleY);
        bool invertible = false;
        const QTransform inv = devXf.inverted(&invertible);
        if (!invertible)
            return false;
        QRectF devBr = devPath.boundingRect().intersected(QRectF(QPointF(0.0, 0.0), m_targetPxF));
        if (m_hasClip && !m_deviceClipPath.isEmpty())
            devBr = devBr.intersected(m_deviceClipPath.boundingRect());
        if (devBr.isEmpty())
            return true; // nothing of it is visible
        const QRectF rawBr = rawPath.boundingRect().adjusted(-1.0, -1.0, 1.0, 1.0);
        const QRectF r = inv.mapRect(devBr.adjusted(-2.0, -2.0, 2.0, 2.0)).intersected(rawBr);
        if (r.isEmpty())
            return true;
        constexpr double kStep = 8.0;
        constexpr int kMaxLinesPerDir = 20005;
        const double nLines = (hor ? r.height() : 0.0) + (ver ? r.width() : 0.0)
                + ((bdiag ? 1.0 : 0.0) + (fdiag ? 1.0 : 0.0)) * (r.width() + r.height());
        if (!std::isfinite(nLines) || nLines / kStep > 20000.0)
            return false;

        QPainterPath hatch; // horizontal and vertical lines
        QPainterPath diag;  // diagonal lines
        auto checkStep = [](double cur, double prev, int &count) -> bool {
            return std::isfinite(cur) && cur > prev && ++count <= kMaxLinesPerDir;
        };
        if (hor) {
            int steps = 0;
            double prev = -std::numeric_limits<double>::infinity();
            for (double y = std::floor(r.top() / kStep) * kStep;
                 y <= r.bottom() && checkStep(y, prev, steps); prev = y, y += kStep) {
                hatch.moveTo(r.left(), y + 0.5);
                hatch.lineTo(r.right(), y + 0.5);
            }
            if (steps > kMaxLinesPerDir)
                return false;
        }
        if (ver) {
            int steps = 0;
            double prev = -std::numeric_limits<double>::infinity();
            for (double x = std::floor(r.left() / kStep) * kStep;
                 x <= r.right() && checkStep(x, prev, steps); prev = x, x += kStep) {
                hatch.moveTo(x + 0.5, r.top());
                hatch.lineTo(x + 0.5, r.bottom());
            }
            if (steps > kMaxLinesPerDir)
                return false;
        }
        if (bdiag) { // x + y = c
            int steps = 0;
            double prev = -std::numeric_limits<double>::infinity();
            const double cEnd = r.right() + r.bottom() + kStep;
            for (double c = std::floor((r.left() + r.top()) / kStep) * kStep;
                 c <= cEnd && checkStep(c, prev, steps); prev = c, c += kStep) {
                diag.moveTo(c - r.top(), r.top());
                diag.lineTo(c - r.bottom(), r.bottom());
            }
            if (steps > kMaxLinesPerDir)
                return false;
        }
        if (fdiag) { // y - x = c
            int steps = 0;
            double prev = -std::numeric_limits<double>::infinity();
            const double cEnd = r.bottom() - r.left() + kStep;
            for (double c = std::floor((r.top() - r.right()) / kStep) * kStep;
                 c <= cEnd && checkStep(c, prev, steps); prev = c, c += kStep) {
                diag.moveTo(r.top() - c, r.top());
                diag.lineTo(r.bottom() - c, r.bottom());
            }
            if (steps > kMaxLinesPerDir)
                return false;
        }

        Gdiplus::GraphicsPath clipGp;
        buildGdiplusPath(devPath, clipGp, true);
        const QColor c = m_brush.color();
        const double tScale = std::hypot(m_transform.m11(), m_transform.m12());
        const double w = (tScale > 0.0 ? tScale : 1.0) * 0.5 * (m_scaleX + m_scaleY);
        const Gdiplus::GraphicsState saved = m_gfx->Save();
        m_gfx->SetClip(&clipGp, Gdiplus::CombineModeIntersect);
        m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        // A pattern line is one pixel wide across a row of the 8x8 tile, so a diagonal one is
        // 1/sqrt(2) pixel wide measured across the line.
        const double kInvSqrt2 = 0.70710678118654752;
        const std::pair<const QPainterPath *, double> sets[2] = { { &hatch, w },
                                                                  { &diag, w * kInvSqrt2 } };
        for (const auto &set : sets) {
            if (set.first->isEmpty())
                continue;
            Gdiplus::GraphicsPath lineGp;
            buildGdiplusPath(devXf.map(*set.first), lineGp, false);
            Gdiplus::Pen pen(Gdiplus::Color(255, c.red(), c.green(), c.blue()),
                             static_cast<Gdiplus::REAL>(std::max(0.25, set.second)));
            pen.SetLineCap(Gdiplus::LineCapFlat, Gdiplus::LineCapFlat, Gdiplus::DashCapFlat);
            m_gfx->DrawPath(&pen, &lineGp);
        }
        m_gfx->Restore(saved);
        return true;
    }

    //! Fills with the opaque m_brush: solid as a GDI+ fill, hatches as vector lines, dense
    //! patterns and textures as a raster tile.
    void fillOpaque(const QPainterPath &rawPath, const QPainterPath &devPath) const
    {
        if (isHatchBrush() && fillHatchVector(rawPath, devPath))
            return;
        // The pattern itself has no finer detail than its pixels; 2x keeps the tile (stored twice,
        // as EMF+ image and GDI AlphaBlend) about half the size of the 3x used for translucency.
        if ((isHatchBrush() || brushNeedsRaster())
            && blendTranslucentPath(rawPath, devPath, true, false, 2.0))
            return;
        Gdiplus::GraphicsPath gpFill;
        buildGdiplusPath(devPath, gpFill, true);
        m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        std::unique_ptr<Gdiplus::Brush> gbrush = createGdiplusBrush(255);
        m_gfx->FillPath(gbrush.get(), &gpFill);
    }

    std::unique_ptr<Gdiplus::Brush> createGdiplusBrush(int alpha = 255) const
    {
        const QColor c = m_brush.color();
        const Gdiplus::Color fg(static_cast<BYTE>(std::clamp(alpha, 0, 255)), c.red(), c.green(),
                                c.blue());
        const Gdiplus::Color transparentBg(0, 255, 255, 255);

        switch (m_brush.style()) {
        case Qt::HorPattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyleHorizontal, fg,
                                                         transparentBg);
        case Qt::VerPattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyleVertical, fg,
                                                         transparentBg);
        case Qt::CrossPattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyleCross, fg,
                                                         transparentBg);
        case Qt::BDiagPattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyleBackwardDiagonal, fg,
                                                         transparentBg);
        case Qt::FDiagPattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyleForwardDiagonal, fg,
                                                         transparentBg);
        case Qt::DiagCrossPattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyleDiagonalCross, fg,
                                                         transparentBg);
        case Qt::Dense1Pattern:
        case Qt::Dense2Pattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyle75Percent, fg,
                                                         transparentBg);
        case Qt::Dense3Pattern:
        case Qt::Dense4Pattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyle50Percent, fg,
                                                         transparentBg);
        case Qt::Dense5Pattern:
        case Qt::Dense6Pattern:
        case Qt::Dense7Pattern:
            return std::make_unique<Gdiplus::HatchBrush>(Gdiplus::HatchStyle25Percent, fg,
                                                         transparentBg);
        default:
            return std::make_unique<Gdiplus::SolidBrush>(fg);
        }
    }

    bool alphaBlendPremulImageViaHdc(const QImage &premul, int dstX, int dstY, int dstW, int dstH,
                                     int sca = 255) const
    {
        if (!m_gfx || premul.isNull() || dstW <= 0 || dstH <= 0 || sca <= 0)
            return false;

        const int srcW = premul.width();
        const int srcH = premul.height();
        if (srcW <= 0 || srcH <= 0)
            return false;

        BITMAPINFO bmiAlpha{};
        bmiAlpha.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmiAlpha.bmiHeader.biWidth = srcW;
        bmiAlpha.bmiHeader.biHeight = srcH; // positive bottom-up DIB for reliable EMF playback
        bmiAlpha.bmiHeader.biPlanes = 1;
        bmiAlpha.bmiHeader.biBitCount = 32;
        bmiAlpha.bmiHeader.biCompression = BI_RGB;

        void *bits = nullptr;
        HDC memDc = CreateCompatibleDC(nullptr);
        if (!memDc)
            return false;

        HBITMAP hBmp = CreateDIBSection(memDc, &bmiAlpha, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!hBmp || !bits) {
            if (hBmp)
                DeleteObject(hBmp);
            DeleteDC(memDc);
            return false;
        }

        auto *dstBytes = static_cast<unsigned char *>(bits);
        const size_t rowBytes = static_cast<size_t>(srcW) * 4u;
        for (int y = 0; y < srcH; ++y) {
            std::memcpy(dstBytes + static_cast<size_t>(srcH - 1 - y) * rowBytes,
                        premul.constScanLine(y), rowBytes);
        }

        HGDIOBJ oldBmp = SelectObject(memDc, hBmp);
        BLENDFUNCTION bf{};
        bf.BlendOp = AC_SRC_OVER;
        bf.BlendFlags = 0;
        bf.SourceConstantAlpha = static_cast<BYTE>(std::clamp(sca, 0, 255));
        bf.AlphaFormat = AC_SRC_ALPHA;

        HDC targetHdc = m_gfx->GetHDC();
        BOOL blended = FALSE;
        if (targetHdc) {
            int savedDc = SaveDC(targetHdc);
            if (m_hasClip && !m_deviceClipPath.isEmpty()) {
                SetPolyFillMode(targetHdc, m_deviceClipPath.fillRule() == Qt::WindingFill
                                                   ? WINDING
                                                   : ALTERNATE);
                BeginPath(targetHdc);
                const int cnt = m_deviceClipPath.elementCount();
                bool hasSub = false;
                for (int i = 0; i < cnt; ++i) {
                    const QPainterPath::Element &el = m_deviceClipPath.elementAt(i);
                    if (el.type == QPainterPath::MoveToElement) {
                        if (hasSub)
                            CloseFigure(targetHdc);
                        MoveToEx(targetHdc, static_cast<int>(std::lround(el.x)),
                                 static_cast<int>(std::lround(el.y)), nullptr);
                        hasSub = true;
                    } else if (el.type == QPainterPath::LineToElement) {
                        LineTo(targetHdc, static_cast<int>(std::lround(el.x)),
                               static_cast<int>(std::lround(el.y)));
                    } else if (el.type == QPainterPath::CurveToElement && i + 2 < cnt) {
                        const QPainterPath::Element &d1 = m_deviceClipPath.elementAt(i + 1);
                        const QPainterPath::Element &d2 = m_deviceClipPath.elementAt(i + 2);
                        POINT pts[3] = {
                            { static_cast<LONG>(std::lround(el.x)),
                              static_cast<LONG>(std::lround(el.y)) },
                            { static_cast<LONG>(std::lround(d1.x)),
                              static_cast<LONG>(std::lround(d1.y)) },
                            { static_cast<LONG>(std::lround(d2.x)),
                              static_cast<LONG>(std::lround(d2.y)) }
                        };
                        PolyBezierTo(targetHdc, pts, 3);
                        i += 2;
                    }
                }
                if (hasSub)
                    CloseFigure(targetHdc);
                EndPath(targetHdc);
                SelectClipPath(targetHdc, RGN_COPY);
            }
            blended = GdiAlphaBlend(targetHdc, dstX, dstY, dstW, dstH, memDc, 0, 0, srcW, srcH, bf);
            if (savedDc != 0)
                RestoreDC(targetHdc, savedDc);
            m_gfx->ReleaseHDC(targetHdc);
            restoreGdiplusState();
        }

        SelectObject(memDc, oldBmp);
        DeleteObject(hBmp);
        DeleteDC(memDc);
        return blended != FALSE;
    }

    bool drawPremulImageDual(const QImage &premul, Gdiplus::REAL fx, Gdiplus::REAL fy,
                             Gdiplus::REAL fw, Gdiplus::REAL fh, int sca = 255) const
    {
        if (!m_gfx || premul.isNull() || fw <= 0.0f || fh <= 0.0f || sca <= 0)
            return false;

        QImage src = (premul.format() == QImage::Format_ARGB32_Premultiplied)
                ? premul
                : premul.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (src.isNull() || src.width() <= 0 || src.height() <= 0)
            return false;

        if (sca < 255) {
            QImage faded(src.size(), QImage::Format_ARGB32_Premultiplied);
            faded.fill(Qt::transparent);
            QPainter ap(&faded);
            ap.setOpacity(double(std::clamp(sca, 0, 255)) / 255.0);
            ap.drawImage(0, 0, src);
            ap.end();
            src = faded;
        }

        bool okEmfPlus = false;
        {
            Gdiplus::Bitmap gdipBmp(src.width(), src.height(), src.bytesPerLine(),
                                    PixelFormat32bppPARGB, const_cast<BYTE *>(src.constBits()));
            if (gdipBmp.GetLastStatus() == Gdiplus::Ok) {
                static const BYTE kBegTag[8] = { 'T', 'G', 'A', 'B', '_', 'B', 'E', 'G' };
                static const BYTE kEndTag[8] = { 'T', 'G', 'A', 'B', '_', 'E', 'N', 'D' };
                m_gfx->AddMetafileComment(kBegTag, 8);
                const Gdiplus::PixelOffsetMode prevOffset = m_gfx->GetPixelOffsetMode();
                m_gfx->SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                m_gfx->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                okEmfPlus = (m_gfx->DrawImage(&gdipBmp, Gdiplus::RectF(fx, fy, fw, fh))
                             == Gdiplus::Ok);
                m_gfx->SetPixelOffsetMode(prevOffset);
                m_gfx->AddMetafileComment(kEndTag, 8);
            }
        }

        const int dstX = static_cast<int>(std::lround(fx));
        const int dstY = static_cast<int>(std::lround(fy));
        const int dstW = std::max(1, static_cast<int>(std::lround(fw)));
        const int dstH = std::max(1, static_cast<int>(std::lround(fh)));
        const bool okGdi = alphaBlendPremulImageViaHdc(src, dstX, dstY, dstW, dstH, 255);
        return okEmfPlus || okGdi;
    }

    bool blendTranslucentPath(const QPainterPath &rawPath, const QPainterPath &devPath, bool doFill,
                              bool doStroke, double supersample = 3.0) const
    {
        if ((!doFill && !doStroke) || !m_gfx || devPath.elementCount() <= 0)
            return false;

        const QRectF rawBr = devPath.boundingRect();
        if (rawBr.isEmpty() && !doStroke)
            return false;

        const double pad = (doStroke ? computeDevicePenWidth() : 0.0) + 2.0;
        QRectF br = rawBr.adjusted(-pad, -pad, pad, pad);
        if (m_hasClip && !m_deviceClipPath.isEmpty())
            br = br.intersected(m_deviceClipPath.boundingRect().adjusted(-2.0, -2.0, 2.0, 2.0));
        if (br.isEmpty() || !std::isfinite(br.left()) || !std::isfinite(br.top())
            || !std::isfinite(br.right()) || !std::isfinite(br.bottom())
            || !std::isfinite(m_targetPxF.width()) || !std::isfinite(m_targetPxF.height())) {
            return false;
        }

        const double targetW = std::clamp(std::ceil(m_targetPxF.width()), 1.0,
                                          double(std::numeric_limits<int>::max() / 2));
        const double targetH = std::clamp(std::ceil(m_targetPxF.height()), 1.0,
                                          double(std::numeric_limits<int>::max() / 2));
        const int dstX = static_cast<int>(std::clamp(std::floor(br.left()), 0.0, targetW));
        const int dstY = static_cast<int>(std::clamp(std::floor(br.top()), 0.0, targetH));
        const int dstR = static_cast<int>(std::clamp(std::ceil(br.right()), 0.0, targetW));
        const int dstB = static_cast<int>(std::clamp(std::ceil(br.bottom()), 0.0, targetH));
        const int dstW = dstR - dstX;
        const int dstH = dstB - dstY;
        if (dstW <= 0 || dstH <= 0)
            return false;

        double ss = std::max(1.0, supersample);
        const double maxDim = double(std::max(dstW, dstH));
        if (maxDim * ss > 2048.0)
            ss = std::max(1.0, 2048.0 / maxDim);

        const int imgW = std::max(1, static_cast<int>(std::lround(dstW * ss)));
        const int imgH = std::max(1, static_cast<int>(std::lround(dstH * ss)));
        const double effSx = double(imgW) / double(dstW);
        const double effSy = double(imgH) / double(dstH);

        QImage tile(imgW, imgH, QImage::Format_ARGB32_Premultiplied);
        tile.fill(Qt::transparent);
        {
            QPainter tp(&tile);
            tp.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, true);
            tp.setOpacity(m_opacity);
            tp.translate(-double(dstX) * effSx, -double(dstY) * effSy);
            tp.scale(effSx, effSy);
            if (m_hasClip && !m_deviceClipPath.isEmpty())
                tp.setClipPath(m_deviceClipPath);
            tp.scale(m_scaleX, m_scaleY);
            tp.setTransform(m_transform, true);

            if (doFill) {
                tp.setPen(Qt::NoPen);
                tp.setBrush(m_brush);
                tp.drawPath(rawPath);
            }
            if (doStroke) {
                QPen effPen = m_pen;
                if (effPen.isCosmetic() || effPen.widthF() <= 0.0) {
                    const double baseW = (effPen.widthF() <= 0.0) ? 1.0 : effPen.widthF();
                    effPen.setCosmetic(true);
                    effPen.setWidthF(baseW * 0.5 * (effSx * m_scaleX + effSy * m_scaleY));
                }
                tp.setBrush(Qt::NoBrush);
                tp.setPen(effPen);
                tp.drawPath(rawPath);
            }
            tp.end();
        }

        return drawPremulImageDual(tile, static_cast<Gdiplus::REAL>(dstX),
                                   static_cast<Gdiplus::REAL>(dstY),
                                   static_cast<Gdiplus::REAL>(dstW),
                                   static_cast<Gdiplus::REAL>(dstH), 255);
    }

    void updateState(const QPaintEngineState &state) override
    {
        const DirtyFlags flags = state.state();
        if (flags & DirtyPen)
            m_pen = state.pen();
        if (flags & DirtyBrush)
            m_brush = state.brush();
        if (flags & DirtyFont)
            m_font = state.font();
        if (flags & DirtyTransform)
            m_transform = state.transform();
        if (flags & DirtyOpacity)
            m_opacity = state.opacity();

        if (flags & (DirtyClipEnabled | DirtyClipPath | DirtyClipRegion)) {
            if (!m_gfx || !painter() || !painter()->hasClipping()) {
                if (m_gfx)
                    m_gfx->ResetClip();
                m_hasClip = false;
                m_deviceClipPath = QPainterPath();
            } else {
                const QPainterPath clip = painter()->clipPath();
                if (clip.isEmpty()) {
                    m_gfx->ResetClip();
                    m_hasClip = false;
                    m_deviceClipPath = QPainterPath();
                } else {
                    m_deviceClipPath = mapToDevicePath(clip, painter()->transform());
                    m_hasClip = true;
                    Gdiplus::GraphicsPath clipGp;
                    buildGdiplusPath(m_deviceClipPath, clipGp, true);
                    m_gfx->SetClip(&clipGp, Gdiplus::CombineModeReplace);
                }
            }
        }
    }

    void drawPath(const QPainterPath &path) override
    {
        if (!m_gfx || path.isEmpty() || m_opacity <= 0.0)
            return;

        const int brushAlpha =
                std::clamp(static_cast<int>(std::lround(m_brush.color().alpha() * m_opacity)), 0, 255);
        const int penAlpha =
                std::clamp(static_cast<int>(std::lround(m_pen.color().alpha() * m_opacity)), 0, 255);
        const bool hasBrush = (m_brush.style() != Qt::NoBrush && brushAlpha > 0);
        const bool hasPen = (m_pen.style() != Qt::NoPen && penAlpha > 0);
        if (!hasBrush && !hasPen)
            return;

        const QPainterPath devPath = mapToDevicePath(path, m_transform);
        const bool translucentBrush = hasBrush && (brushAlpha < 255);
        const bool translucentPen = hasPen && (penAlpha < 255);

        if (translucentBrush || translucentPen) {
            if (translucentBrush && translucentPen) {
                if (blendTranslucentPath(path, devPath, true, true))
                    return;
            } else {
                if (hasBrush) {
                    if (translucentBrush)
                        blendTranslucentPath(path, devPath, true, false);
                    else
                        fillOpaque(path, devPath);
                }
                if (hasPen) {
                    if (translucentPen) {
                        blendTranslucentPath(path, devPath, false, true);
                    } else {
                        Gdiplus::GraphicsPath gpStroke;
                        buildGdiplusPath(devPath, gpStroke, false);
                        m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                        Gdiplus::Pen gpen(Gdiplus::Color(255, 0, 0, 0), 1.0f);
                        configureGdiplusPen(gpen, 255);
                        m_gfx->DrawPath(&gpen, &gpStroke);
                    }
                }
                return;
            }
        }

        m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        if (hasBrush && brushAlpha == 255) {
            fillOpaque(path, devPath);
            m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        } else if (hasBrush) {
            Gdiplus::GraphicsPath gpFill;
            buildGdiplusPath(devPath, gpFill, true);
            std::unique_ptr<Gdiplus::Brush> gbrush = createGdiplusBrush(brushAlpha);
            m_gfx->FillPath(gbrush.get(), &gpFill);
        }
        if (hasPen) {
            Gdiplus::GraphicsPath gpStroke;
            buildGdiplusPath(devPath, gpStroke, false);
            Gdiplus::Pen gpen(Gdiplus::Color(255, 0, 0, 0), 1.0f);
            configureGdiplusPen(gpen, penAlpha);
            m_gfx->DrawPath(&gpen, &gpStroke);
        }
    }

    void drawPolygon(const QPointF *points, int pointCount, PolygonDrawMode mode) override
    {
        if (!m_gfx || !points || pointCount < 2 || m_opacity <= 0.0)
            return;

        const int brushAlpha =
                std::clamp(static_cast<int>(std::lround(m_brush.color().alpha() * m_opacity)), 0, 255);
        const int penAlpha =
                std::clamp(static_cast<int>(std::lround(m_pen.color().alpha() * m_opacity)), 0, 255);
        const bool hasBrush =
                (mode != PolylineMode && m_brush.style() != Qt::NoBrush && brushAlpha > 0);
        const bool hasPen = (m_pen.style() != Qt::NoPen && penAlpha > 0);
        if (!hasBrush && !hasPen)
            return;

        if ((hasBrush && (brushAlpha < 255 || brushNeedsRaster() || isHatchBrush()))
            || (hasPen && penAlpha < 255)) {
            QPainterPath path;
            path.setFillRule(mode == WindingMode ? Qt::WindingFill : Qt::OddEvenFill);
            path.moveTo(points[0]);
            for (int i = 1; i < pointCount; ++i)
                path.lineTo(points[i]);
            if (mode != PolylineMode)
                path.closeSubpath();
            drawPath(path);
            return;
        }

        std::vector<Gdiplus::PointF> gpts(static_cast<size_t>(pointCount));
        for (int i = 0; i < pointCount; ++i)
            gpts[static_cast<size_t>(i)] = mapPointF(points[i]);

        m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        if (mode == PolylineMode) {
            if (hasPen) {
                Gdiplus::Pen gpen(Gdiplus::Color(255, 0, 0, 0), 1.0f);
                configureGdiplusPen(gpen, 255);
                m_gfx->DrawLines(&gpen, gpts.data(), pointCount);
            }
        } else {
            if (hasBrush) {
                std::unique_ptr<Gdiplus::Brush> gbrush = createGdiplusBrush(255);
                m_gfx->FillPolygon(gbrush.get(), gpts.data(), pointCount,
                                   mode == WindingMode ? Gdiplus::FillModeWinding
                                                       : Gdiplus::FillModeAlternate);
            }
            if (hasPen) {
                Gdiplus::Pen gpen(Gdiplus::Color(255, 0, 0, 0), 1.0f);
                configureGdiplusPen(gpen, 255);
                m_gfx->DrawPolygon(&gpen, gpts.data(), pointCount);
            }
        }
    }

    void drawPolygon(const QPoint *points, int pointCount, PolygonDrawMode mode) override
    {
        if (!points || pointCount < 2)
            return;
        std::vector<QPointF> pts(static_cast<size_t>(pointCount));
        for (int i = 0; i < pointCount; ++i)
            pts[static_cast<size_t>(i)] = QPointF(points[i]);
        drawPolygon(pts.data(), pointCount, mode);
    }

    void drawLines(const QLineF *lines, int lineCount) override
    {
        if (!m_gfx || !lines || lineCount <= 0 || m_opacity <= 0.0)
            return;

        const int penAlpha =
                std::clamp(static_cast<int>(std::lround(m_pen.color().alpha() * m_opacity)), 0, 255);
        if (m_pen.style() == Qt::NoPen || penAlpha <= 0)
            return;

        if (penAlpha < 255) {
            QPainterPath linePath;
            for (int i = 0; i < lineCount; ++i) {
                linePath.moveTo(lines[i].p1());
                linePath.lineTo(lines[i].p2());
            }
            drawPath(linePath);
            return;
        }

        m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Pen gpen(Gdiplus::Color(255, 0, 0, 0), 1.0f);
        configureGdiplusPen(gpen, 255);
        for (int i = 0; i < lineCount; ++i) {
            const Gdiplus::PointF p1 = mapPointF(lines[i].p1());
            const Gdiplus::PointF p2 = mapPointF(lines[i].p2());
            m_gfx->DrawLine(&gpen, p1, p2);
        }
    }

    void drawLines(const QLine *lines, int lineCount) override
    {
        if (!lines || lineCount <= 0)
            return;
        std::vector<QLineF> lf(static_cast<size_t>(lineCount));
        for (int i = 0; i < lineCount; ++i)
            lf[static_cast<size_t>(i)] = QLineF(lines[i]);
        drawLines(lf.data(), lineCount);
    }

    void drawRects(const QRectF *rects, int rectCount) override
    {
        if (!m_gfx || !rects || rectCount <= 0 || m_opacity <= 0.0)
            return;

        const int brushAlpha =
                std::clamp(static_cast<int>(std::lround(m_brush.color().alpha() * m_opacity)), 0, 255);
        const int penAlpha =
                std::clamp(static_cast<int>(std::lround(m_pen.color().alpha() * m_opacity)), 0, 255);
        const bool hasBrush = (m_brush.style() != Qt::NoBrush && brushAlpha > 0);
        const bool hasPen = (m_pen.style() != Qt::NoPen && penAlpha > 0);
        if (!hasBrush && !hasPen)
            return;

        const bool axisAligned = (std::fabs(m_transform.m12()) < 1e-9
                                  && std::fabs(m_transform.m21()) < 1e-9
                                  && m_transform.isAffine());

        if (axisAligned && hasBrush && brushAlpha == 255 && !hasPen
            && m_brush.style() == Qt::SolidPattern) {
            const QColor c = m_brush.color();
            Gdiplus::SolidBrush sbr(Gdiplus::Color(255, c.red(), c.green(), c.blue()));
            m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeNone);
            for (int i = 0; i < rectCount; ++i) {
                const Gdiplus::PointF pTL = mapPointF(rects[i].topLeft());
                const Gdiplus::PointF pBR = mapPointF(rects[i].bottomRight());
                Gdiplus::REAL x0 = std::min(pTL.X, pBR.X);
                Gdiplus::REAL y0 = std::min(pTL.Y, pBR.Y);
                Gdiplus::REAL rw = std::fabs(pBR.X - pTL.X);
                Gdiplus::REAL rh = std::fabs(pBR.Y - pTL.Y);
                if (x0 <= 0.5f && y0 <= 0.5f
                    && rw >= static_cast<Gdiplus::REAL>(m_targetPxF.width() - 1.0)
                    && rh >= static_cast<Gdiplus::REAL>(m_targetPxF.height() - 1.0)) {
                    x0 = -1.0f;
                    y0 = -1.0f;
                    rw = static_cast<Gdiplus::REAL>(m_targetPxF.width() + 2.0);
                    rh = static_cast<Gdiplus::REAL>(m_targetPxF.height() + 2.0);
                }
                m_gfx->FillRectangle(&sbr, x0, y0, rw, rh);
            }
            m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            return;
        }

        for (int i = 0; i < rectCount; ++i) {
            const QRectF &r = rects[i];
            const QPointF poly[4] = { r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft() };
            drawPolygon(poly, 4, OddEvenMode);
        }
    }

    void drawRects(const QRect *rects, int rectCount) override
    {
        if (!rects || rectCount <= 0)
            return;
        std::vector<QRectF> rf(static_cast<size_t>(rectCount));
        for (int i = 0; i < rectCount; ++i)
            rf[static_cast<size_t>(i)] =
                    QRectF(rects[i].left(), rects[i].top(), rects[i].width(), rects[i].height());
        drawRects(rf.data(), rectCount);
    }

    void drawEllipse(const QRectF &rect) override
    {
        if (!m_gfx || rect.isEmpty() || m_opacity <= 0.0)
            return;

        const int brushAlpha =
                std::clamp(static_cast<int>(std::lround(m_brush.color().alpha() * m_opacity)), 0, 255);
        const int penAlpha =
                std::clamp(static_cast<int>(std::lround(m_pen.color().alpha() * m_opacity)), 0, 255);
        const bool hasBrush = (m_brush.style() != Qt::NoBrush && brushAlpha > 0);
        const bool hasPen = (m_pen.style() != Qt::NoPen && penAlpha > 0);
        if (!hasBrush && !hasPen)
            return;

        const bool axisAligned = (std::fabs(m_transform.m12()) < 1e-9
                                  && std::fabs(m_transform.m21()) < 1e-9
                                  && m_transform.isAffine());

        if (axisAligned
            && (!hasBrush || (brushAlpha == 255 && !brushNeedsRaster() && !isHatchBrush()))
            && (!hasPen || penAlpha == 255)) {
            const Gdiplus::PointF pTL = mapPointF(rect.topLeft());
            const Gdiplus::PointF pBR = mapPointF(rect.bottomRight());
            const Gdiplus::RectF er(std::min(pTL.X, pBR.X), std::min(pTL.Y, pBR.Y),
                                    std::fabs(pBR.X - pTL.X), std::fabs(pBR.Y - pTL.Y));
            m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            if (hasBrush) {
                std::unique_ptr<Gdiplus::Brush> gbrush = createGdiplusBrush(255);
                m_gfx->FillEllipse(gbrush.get(), er);
            }
            if (hasPen) {
                Gdiplus::Pen gpen(Gdiplus::Color(255, 0, 0, 0), 1.0f);
                configureGdiplusPen(gpen, 255);
                m_gfx->DrawEllipse(&gpen, er);
            }
            return;
        }

        QPainterPath p;
        p.addEllipse(rect);
        drawPath(p);
    }

    void drawEllipse(const QRect &rect) override { drawEllipse(QRectF(rect)); }

    void drawPoints(const QPointF *points, int pointCount) override
    {
        if (!m_gfx || !points || pointCount <= 0 || m_opacity <= 0.0)
            return;

        const int penAlpha =
                std::clamp(static_cast<int>(std::lround(m_pen.color().alpha() * m_opacity)), 0, 255);
        if (m_pen.style() == Qt::NoPen || penAlpha <= 0)
            return;

        const double diam = std::max(1.6, computeDevicePenWidth());
        const double rad = 0.5 * diam;
        if (penAlpha < 255) {
            QPainterPath dotsPath;
            dotsPath.setFillRule(Qt::WindingFill);
            const double rx = rad / std::max(1e-6, m_scaleX);
            const double ry = rad / std::max(1e-6, m_scaleY);
            for (int i = 0; i < pointCount; ++i)
                dotsPath.addEllipse(points[i], rx, ry);
            QBrush savedBrush = m_brush;
            QPen savedPen = m_pen;
            m_brush = QBrush(m_pen.color(), Qt::SolidPattern);
            m_pen = QPen(Qt::NoPen);
            drawPath(dotsPath);
            m_brush = savedBrush;
            m_pen = savedPen;
            return;
        }

        const QColor c = m_pen.color();
        Gdiplus::SolidBrush dotBrush(Gdiplus::Color(255, c.red(), c.green(), c.blue()));
        m_gfx->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        const Gdiplus::REAL dF = static_cast<Gdiplus::REAL>(diam);
        const Gdiplus::REAL rF = static_cast<Gdiplus::REAL>(rad);
        for (int i = 0; i < pointCount; ++i) {
            const Gdiplus::PointF gp = mapPointF(points[i]);
            m_gfx->FillEllipse(&dotBrush, gp.X - rF, gp.Y - rF, dF, dF);
        }
    }

    void drawPoints(const QPoint *points, int pointCount) override
    {
        if (!points || pointCount <= 0)
            return;
        std::vector<QPointF> pf(static_cast<size_t>(pointCount));
        for (int i = 0; i < pointCount; ++i)
            pf[static_cast<size_t>(i)] = QPointF(points[i]);
        drawPoints(pf.data(), pointCount);
    }

    void drawTextItem(const QPointF &p, const QTextItem &textItem) override
    {
        if (!m_gfx)
            return;
        const QString text = textItem.text();
        if (text.isEmpty() || m_opacity <= 0.0)
            return;

        const int textAlpha =
                std::clamp(static_cast<int>(std::lround(m_pen.color().alpha() * m_opacity)), 0, 255);
        if (textAlpha <= 0)
            return;

        const QPointF p0 = m_transform.map(p);
        const QPointF px = m_transform.map(p + QPointF(1.0, 0.0)) - p0;
        const QPointF py = m_transform.map(p + QPointF(0.0, 1.0)) - p0;

        const double dx = px.x() * m_scaleX;
        const double dy = px.y() * m_scaleY;
        const double angleDeg = std::atan2(dy, dx) * (180.0 / 3.14159265358979323846);

        double hScale = std::hypot(dx, dy);
        if (hScale <= 0.0)
            hScale = m_scaleX;

        double vScale = std::hypot(py.x() * m_scaleX, py.y() * m_scaleY);
        if (vScale <= 0.0)
            vScale = m_scaleY;

        const QFont f = textItem.font();
        double logicalPxHeight = 12.0;
        if (f.pixelSize() > 0) {
            logicalPxHeight = double(f.pixelSize());
        } else if (f.pointSizeF() > 0.0) {
            logicalPxHeight = f.pointSizeF() * double(m_dpiY) / 72.0;
        }
        // QTextDocument (used by QwtRichTextEngine for <i>, <sub>, <sup> spans) lays out glyphs
        // in screen logical coordinates and shrinks <sub>/<sup> inside QFontEngine (~2/3 size)
        // while keeping textItem.font().pointSizeF() at the parent font size (and leaving
        // textItem.ascent()/descent() at whole-line bounds). Detect true DPI & sub/superscript
        // scale from textItem.width() vs unshrunk QFontMetricsF::horizontalAdvance(text).
        {
            const QFontMetricsF fmScreen(f);
            const QFontMetricsF fmDev =
                    paintDevice() ? QFontMetricsF(f, paintDevice()) : fmScreen;
            const double devAsc = fmDev.ascent();
            const double scrAsc = fmScreen.ascent();
            double dpiFactor = 1.0;
            const QFontMetricsF *refFm = &fmDev;
            if (devAsc > 1.0 && scrAsc > 1.0 && std::fabs(scrAsc / devAsc - 1.0) > 0.02) {
                const double tiLineH = textItem.ascent() + textItem.descent();
                const double devLineH = devAsc + fmDev.descent();
                const double scrLineH = scrAsc + fmScreen.descent();
                if (tiLineH > 1.0
                    && std::fabs(tiLineH - scrLineH) < std::fabs(tiLineH - devLineH)) {
                    dpiFactor = scrAsc / devAsc;
                    refFm = &fmScreen;
                }
            }
            logicalPxHeight *= dpiFactor;

            if (!text.trimmed().isEmpty() && textItem.width() > 0.25) {
                const double refAdv = refFm->horizontalAdvance(text);
                if (refAdv > 0.4) {
                    const double advRatio = textItem.width() / refAdv;
                    if (advRatio > 0.45 && advRatio < 0.84)
                        logicalPxHeight *= advRatio;
                }
            }
        }
        const Gdiplus::REAL emSizePx =
                static_cast<Gdiplus::REAL>(std::max(1.0, logicalPxHeight * vScale));

        std::wstring familyName = f.family().trimmed().toStdWString();
        if (familyName.empty())
            familyName = L"Arial";

        std::unique_ptr<Gdiplus::FontFamily> fam =
                std::make_unique<Gdiplus::FontFamily>(familyName.c_str());
        if (!fam->IsAvailable())
            fam = std::make_unique<Gdiplus::FontFamily>(L"Arial");

        INT styleFlags = Gdiplus::FontStyleRegular;
        if (f.bold())
            styleFlags |= Gdiplus::FontStyleBold;
        if (f.italic())
            styleFlags |= Gdiplus::FontStyleItalic;
        if (f.underline())
            styleFlags |= Gdiplus::FontStyleUnderline;
        if (f.strikeOut())
            styleFlags |= Gdiplus::FontStyleStrikeout;

        INT metricStyle = styleFlags & (Gdiplus::FontStyleBold | Gdiplus::FontStyleItalic);
        if (fam->IsAvailable() && !fam->IsStyleAvailable(metricStyle)) {
            if ((metricStyle & Gdiplus::FontStyleBold)
                && fam->IsStyleAvailable(Gdiplus::FontStyleBold)) {
                metricStyle = Gdiplus::FontStyleBold;
            } else if ((metricStyle & Gdiplus::FontStyleItalic)
                       && fam->IsStyleAvailable(Gdiplus::FontStyleItalic)) {
                metricStyle = Gdiplus::FontStyleItalic;
            } else {
                metricStyle = Gdiplus::FontStyleRegular;
            }
            styleFlags = metricStyle
                    | (styleFlags & (Gdiplus::FontStyleUnderline | Gdiplus::FontStyleStrikeout));
        }

        const UINT16 emH = fam->IsAvailable() ? fam->GetEmHeight(metricStyle) : 2048;
        const UINT16 cellAsc = fam->IsAvailable() ? fam->GetCellAscent(metricStyle) : 1854;
        const Gdiplus::REAL ascentPx =
                (emH > 0) ? (emSizePx * static_cast<Gdiplus::REAL>(cellAsc)
                             / static_cast<Gdiplus::REAL>(emH))
                          : (emSizePx * 0.9052734f);

        Gdiplus::Font gdipFont(fam.get(), emSizePx, styleFlags, Gdiplus::UnitPixel);
        Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
        INT sflags = fmt.GetFormatFlags();
        sflags |= Gdiplus::StringFormatFlagsNoClip | Gdiplus::StringFormatFlagsNoWrap
                | Gdiplus::StringFormatFlagsMeasureTrailingSpaces;
        sflags &= ~Gdiplus::StringFormatFlagsLineLimit;
        fmt.SetFormatFlags(sflags);

        const QColor tc = m_pen.color();
        Gdiplus::SolidBrush textBrush(
                Gdiplus::Color(static_cast<BYTE>(textAlpha), tc.red(), tc.green(), tc.blue()));

        const Gdiplus::PointF gp = mapPointF(p);
        const bool isSpacedSlashSpan =
                (text.trimmed() == QLatin1String("/")
                 && (text.startsWith(QLatin1Char(' ')) || text.endsWith(QLatin1Char(' ')))
                 && textItem.width() > 1.0);
        const bool hasTrailingSpacedSlash = !isSpacedSlashSpan
                && text.endsWith(QLatin1String(" / ")) && text.size() > 3
                && textItem.width() > 4.0;
        int trailingSpaces = 0;
        if (!isSpacedSlashSpan && !hasTrailingSpacedSlash) {
            while (trailingSpaces < text.size()
                   && text.at(text.size() - 1 - trailingSpaces) == QLatin1Char(' '))
                ++trailingSpaces;
        }
        const QString coreStr = isSpacedSlashSpan ? QStringLiteral("/")
                : hasTrailingSpacedSlash          ? text.chopped(3)
                : (trailingSpaces > 0 && trailingSpaces < text.size())
                ? text.chopped(trailingSpaces)
                : text;
        const std::wstring ws = coreStr.toStdWString();

        const Gdiplus::GraphicsState saved = m_gfx->Save();
        m_gfx->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        m_gfx->TranslateTransform(gp.X, gp.Y);
        if (std::fabs(angleDeg) > 1e-3)
            m_gfx->RotateTransform(static_cast<Gdiplus::REAL>(angleDeg));
        const Gdiplus::REAL spanW = static_cast<Gdiplus::REAL>(textItem.width() * hScale);
        auto measureTrueAdvanceW = [&](const std::wstring &wstr) -> Gdiplus::REAL {
            if (wstr.empty())
                return 0.0f;
            const std::wstring withSentStr = wstr + L"|";
            Gdiplus::RectF withSentBounds;
            Gdiplus::RectF sentBounds;
            m_gfx->MeasureString(withSentStr.c_str(), static_cast<INT>(withSentStr.size()),
                                 &gdipFont, Gdiplus::PointF(0.0f, 0.0f), &fmt, &withSentBounds);
            m_gfx->MeasureString(L"|", 1, &gdipFont, Gdiplus::PointF(0.0f, 0.0f), &fmt,
                                 &sentBounds);
            const Gdiplus::REAL adv = withSentBounds.Width - sentBounds.Width;
            if (adv > 0.5f)
                return adv;
            Gdiplus::RectF fallbackBounds;
            m_gfx->MeasureString(wstr.c_str(), static_cast<INT>(wstr.size()), &gdipFont,
                                 Gdiplus::PointF(0.0f, 0.0f), &fmt, &fallbackBounds);
            return fallbackBounds.Width;
        };

        if (isSpacedSlashSpan) {
            Gdiplus::RectF slashBounds;
            m_gfx->MeasureString(L"/", 1, &gdipFont, Gdiplus::PointF(0.0f, 0.0f), &fmt,
                                 &slashBounds);
            const Gdiplus::REAL drawX = std::max(0.0f, 0.5f * (spanW - slashBounds.Width));
            m_gfx->DrawString(L"/", 1, &gdipFont, Gdiplus::PointF(drawX, -ascentPx), &fmt,
                              &textBrush);
        } else if (hasTrailingSpacedSlash) {
            const QFontMetricsF qfm(f);
            const double fullQtAdv = std::max(1.0, double(qfm.horizontalAdvance(text)));
            const double coreQtAdv = std::clamp(double(qfm.horizontalAdvance(coreStr)), 0.0,
                                                fullQtAdv);
            const Gdiplus::REAL coreSpanW =
                    static_cast<Gdiplus::REAL>(double(spanW) * (coreQtAdv / fullQtAdv));
            const Gdiplus::REAL prefixAdvW = measureTrueAdvanceW(ws);
            Gdiplus::RectF slashBounds;
            m_gfx->MeasureString(L"/", 1, &gdipFont, Gdiplus::PointF(0.0f, 0.0f), &fmt,
                                 &slashBounds);
            const Gdiplus::GraphicsState coreSaved = m_gfx->Save();
            if (ws.size() >= 2 && coreSpanW > 3.0f && prefixAdvW > 1.0f) {
                const Gdiplus::REAL ratio = coreSpanW / prefixAdvW;
                if (ratio > 0.88f && ratio < 1.12f && std::fabs(ratio - 1.0f) > 0.002f)
                    m_gfx->ScaleTransform(ratio, 1.0f);
            }
            m_gfx->DrawString(ws.c_str(), static_cast<INT>(ws.size()), &gdipFont,
                              Gdiplus::PointF(0.0f, -ascentPx), &fmt, &textBrush);
            m_gfx->Restore(coreSaved);

            const Gdiplus::REAL slashBlockW = std::max(0.0f, spanW - coreSpanW);
            const Gdiplus::REAL slashX =
                    coreSpanW + std::max(0.0f, 0.5f * (slashBlockW - slashBounds.Width));
            m_gfx->DrawString(L"/", 1, &gdipFont, Gdiplus::PointF(slashX, -ascentPx), &fmt,
                              &textBrush);
        } else {
            Gdiplus::REAL targetCoreW = spanW;
            if (trailingSpaces > 0 && trailingSpaces < text.size()) {
                const QFontMetricsF qfm(f);
                const double fullQtAdv = std::max(1.0, double(qfm.horizontalAdvance(text)));
                const double coreQtAdv =
                        std::clamp(double(qfm.horizontalAdvance(coreStr)), 0.0, fullQtAdv);
                targetCoreW = static_cast<Gdiplus::REAL>(double(spanW) * (coreQtAdv / fullQtAdv));
            }
            if (ws.size() >= 2 && targetCoreW > 3.0f) {
                const Gdiplus::REAL gdipAdvW = measureTrueAdvanceW(ws);
                if (gdipAdvW > 1.0f) {
                    const Gdiplus::REAL ratio = targetCoreW / gdipAdvW;
                    if (ratio > 0.88f && ratio < 1.12f && std::fabs(ratio - 1.0f) > 0.002f)
                        m_gfx->ScaleTransform(ratio, 1.0f);
                }
            }
            m_gfx->DrawString(ws.c_str(), static_cast<INT>(ws.size()), &gdipFont,
                              Gdiplus::PointF(0.0f, -ascentPx), &fmt, &textBrush);
        }
        m_gfx->Restore(saved);
    }

    void drawImage(const QRectF &r, const QImage &pm, const QRectF &sr,
                   Qt::ImageConversionFlags) override
    {
        if (!m_gfx || pm.isNull() || r.isEmpty() || m_opacity <= 0.0)
            return;

        const int sca = std::clamp(static_cast<int>(std::lround(m_opacity * 255.0)), 0, 255);
        if (sca <= 0)
            return;

        QImage sub = sr.isValid() && !sr.isEmpty() ? pm.copy(sr.toRect()) : pm;
        if (sub.isNull())
            return;

        Gdiplus::PointF pTL = mapPointF(r.topLeft());
        Gdiplus::PointF pBR = mapPointF(r.bottomRight());
        if (m_transform.type() > QTransform::TxScale || m_transform.m11() < 0.0
            || m_transform.m22() < 0.0) {
            // turned or mirrored: the image itself is turned, into the box around the result
            QTransform turn = QTransform::fromScale(r.width() / sub.width(),
                                                    r.height() / sub.height())
                    * m_transform;
            const double enlarge = std::sqrt(std::fabs(turn.determinant()));
            if (enlarge > 0.0)
                turn *= QTransform::fromScale(1.0 / enlarge, 1.0 / enlarge);
            sub = sub.convertToFormat(QImage::Format_ARGB32_Premultiplied)
                          .transformed(turn, Qt::SmoothTransformation);
            const QRectF box = m_transform.mapRect(r);
            pTL = Gdiplus::PointF(static_cast<Gdiplus::REAL>(box.left() * m_scaleX),
                                  static_cast<Gdiplus::REAL>(box.top() * m_scaleY));
            pBR = Gdiplus::PointF(static_cast<Gdiplus::REAL>(box.right() * m_scaleX),
                                  static_cast<Gdiplus::REAL>(box.bottom() * m_scaleY));
            if (sub.isNull())
                return;
        }
        const Gdiplus::REAL fx = std::min(pTL.X, pBR.X);
        const Gdiplus::REAL fy = std::min(pTL.Y, pBR.Y);
        const Gdiplus::REAL fw = std::max(1.0f, std::fabs(pBR.X - pTL.X));
        const Gdiplus::REAL fh = std::max(1.0f, std::fabs(pBR.Y - pTL.Y));

        if (sub.hasAlphaChannel() || m_opacity < 1.0) {
            const QImage premul = sub.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            if (drawPremulImageDual(premul, fx, fy, fw, fh, sca))
                return;
        }

        QImage argbImg = sub.convertToFormat(QImage::Format_ARGB32);
        Gdiplus::Bitmap gdipBmp(argbImg.width(), argbImg.height(), argbImg.bytesPerLine(),
                                PixelFormat32bppRGB, const_cast<BYTE *>(argbImg.constBits()));
        m_gfx->SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        m_gfx->DrawImage(&gdipBmp, Gdiplus::RectF(fx, fy, fw, fh));
    }

    void drawPixmap(const QRectF &r, const QPixmap &pm, const QRectF &sr) override
    {
        if (pm.isNull())
            return;
        drawImage(r, pm.toImage(), sr, Qt::AutoColor);
    }

private:
    Gdiplus::Graphics *m_gfx = nullptr;
    QSize m_logicalPx;
    QSizeF m_targetPxF;
    int m_dpiX = 96;
    int m_dpiY = 96;
    double m_scaleX = 1.0;
    double m_scaleY = 1.0;
    QPen m_pen;
    QBrush m_brush;
    QFont m_font;
    QTransform m_transform;
    bool m_hasClip = false;
    QPainterPath m_deviceClipPath;
    double m_opacity = 1.0;
};

class WinGdiEmfPaintDevice : public QPaintDevice
{
public:
    WinGdiEmfPaintDevice(Gdiplus::Graphics *gfx, QSize logicalPx, QSizeF targetPxF, int dpiX,
                         int dpiY)
        : m_logicalPx(logicalPx),
          m_dpiX(dpiX > 0 ? dpiX : 96),
          m_dpiY(dpiY > 0 ? dpiY : 96),
          m_engine(new WinGdiEmfPaintEngine(gfx, logicalPx, targetPxF, m_dpiX, m_dpiY))
    {
    }

    ~WinGdiEmfPaintDevice() override { delete m_engine; }

    QPaintEngine *paintEngine() const override { return m_engine; }

protected:
    int metric(PaintDeviceMetric m) const override
    {
        switch (m) {
        case PdmWidth:
            return m_logicalPx.width();
        case PdmHeight:
            return m_logicalPx.height();
        case PdmWidthMM:
            return std::max(1, static_cast<int>(std::lround(m_logicalPx.width() * 25.4 / m_dpiX)));
        case PdmHeightMM:
            return std::max(1, static_cast<int>(std::lround(m_logicalPx.height() * 25.4 / m_dpiY)));
        case PdmDpiX:
        case PdmPhysicalDpiX:
            return m_dpiX;
        case PdmDpiY:
        case PdmPhysicalDpiY:
            return m_dpiY;
        case PdmDepth:
            return 32;
        case PdmNumColors:
            return 16777216;
        case PdmDevicePixelRatio:
            return 1;
        case PdmDevicePixelRatioScaled:
            return static_cast<int>(1 * devicePixelRatioFScale());
        default:
            return QPaintDevice::metric(m);
        }
    }

private:
    QSize m_logicalPx;
    int m_dpiX;
    int m_dpiY;
    WinGdiEmfPaintEngine *m_engine;
};

//! Device metrics of the reference DC a metafile is recorded against
struct EmfRefMetrics
{
    int devW = 1, devH = 1; //!< HORZRES / VERTRES (pixels)
    int mmW = 1, mmH = 1;   //!< HORZSIZE / VERTSIZE (mm)
};

EmfRefMetrics emfRefMetrics(HDC ref)
{
    EmfRefMetrics m;
    m.devW = std::max(1, GetDeviceCaps(ref, HORZRES));
    m.devH = std::max(1, GetDeviceCaps(ref, VERTRES));
    m.mmW = std::max(1, GetDeviceCaps(ref, HORZSIZE));
    m.mmH = std::max(1, GetDeviceCaps(ref, VERTSIZE));
    return m;
}

enum class EmfFrameCheck { Ok, DeviceChanged };

/*!
 * The physical size of a copied graph must be the same in every place that states it:
 * PowerPoint sizes the pasted object from the EMF header (rclFrame), the PNG offered beside it is
 * rendered at rclFrame x dpi, and the copy reports extentHm. The drawing itself is recorded in
 * device units of the reference DC (the screen), scaled with that DC's HORZRES/HORZSIZE, so the
 * header is checked here against the metrics the drawing used:
 *  - szlDevice / szlMillimeters differ: the display settings changed while recording (monitor
 *    attached, resolution or scaling changed). The content scale no longer matches the header;
 *    the caller records again.
 *  - rclFrame differs from the requested extent: it is set to the requested extent, so that the
 *    EMF, the PNG and the reported size can never disagree.
 */
EmfFrameCheck enforceEmfFrame(QByteArray &emf, LONG widthHm, LONG heightHm,
                              const EmfRefMetrics &m)
{
    if (emf.size() < static_cast<int>(sizeof(ENHMETAHEADER)))
        return EmfFrameCheck::Ok;
    ENHMETAHEADER h{};
    std::memcpy(&h, emf.constData(), sizeof(h));
    if (h.iType != EMR_HEADER)
        return EmfFrameCheck::Ok;
    if (h.szlDevice.cx != m.devW || h.szlDevice.cy != m.devH || h.szlMillimeters.cx != m.mmW
        || h.szlMillimeters.cy != m.mmH)
        return EmfFrameCheck::DeviceChanged;
    if (h.rclFrame.left != 0 || h.rclFrame.top != 0 || h.rclFrame.right != widthHm
        || h.rclFrame.bottom != heightHm) {
        h.rclFrame = RECTL{ 0, 0, widthHm, heightHm };
        std::memcpy(emf.data(), &h, sizeof(h));
    }
    return EmfFrameCheck::Ok;
}

/*!
 * Records an EMF+ dual metafile of exactly widthHm x heightHm (0.01 mm) against the screen DC.
 * \a draw(gfx, targetPx) paints the content; targetPx is the frame in reference-device pixels.
 * Returns empty bytes when GDI+ fails. The header is checked with enforceEmfFrame(); a recording
 * made while the display settings changed is repeated (at most three attempts).
 */
template <typename DrawFn>
QByteArray recordEmfOfExtent(LONG widthHm, LONG heightHm, DrawFn draw)
{
    QByteArray bytes;
    for (int attempt = 0; attempt < 3; ++attempt) {
        HDC ref = GetDC(nullptr);
        if (!ref)
            return {};
        const EmfRefMetrics m = emfRefMetrics(ref);
        const double targetWf = std::max(1.0, double(widthHm) * double(m.devW) / (100.0 * double(m.mmW)));
        const double targetHf = std::max(1.0, double(heightHm) * double(m.devH) / (100.0 * double(m.mmH)));

        const Gdiplus::RectF frameRect(0.0f, 0.0f, static_cast<Gdiplus::REAL>(widthHm),
                                       static_cast<Gdiplus::REAL>(heightHm));
        Gdiplus::Metafile metafile(ref, frameRect, Gdiplus::MetafileFrameUnitGdi,
                                   Gdiplus::EmfTypeEmfPlusDual, L"ToriGraph");
        ReleaseDC(nullptr, ref);
        if (metafile.GetLastStatus() != Gdiplus::Ok)
            return {};
        {
            Gdiplus::Graphics gfx(&metafile);
            if (gfx.GetLastStatus() == Gdiplus::Ok)
                draw(gfx, QSizeF(targetWf, targetHf));
        }
        bytes.clear();
        if (HENHMETAFILE hemf = metafile.GetHENHMETAFILE()) {
            bytes = SciDAVisEmf::hemfToBytes(hemf);
            DeleteEnhMetaFile(hemf);
        }
        if (bytes.isEmpty())
            return {};
        if (enforceEmfFrame(bytes, widthHm, heightHm, m) == EmfFrameCheck::Ok)
            return bytes;
    }
    // The display kept changing: keep the last recording, but its frame still states the
    // requested size, like every other place that reports it.
    ENHMETAHEADER h{};
    if (bytes.size() >= static_cast<int>(sizeof(h))) {
        std::memcpy(&h, bytes.constData(), sizeof(h));
        if (h.iType == EMR_HEADER) {
            h.rclFrame = RECTL{ 0, 0, widthHm, heightHm };
            std::memcpy(bytes.data(), &h, sizeof(h));
        }
    }
    return bytes;
}

} // namespace

namespace SciDAVisEmf {

bool ensureGdiplusInitialized()
{
    return ensureGdiplusStarted();
}

bool drawHemfWithGdiplus(HDC dc, HENHMETAFILE hemf, const RECT &rc)
{
    if (!dc || !hemf)
        return false;
    const DWORD objType = GetObjectType(dc);
    if (objType == OBJ_ENHMETADC || objType == OBJ_METADC)
        return false;
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w == 0 || h == 0)
        return false;
    if (!ensureGdiplusStarted())
        return false;

    Gdiplus::Graphics gfx(dc);
    if (gfx.GetLastStatus() != Gdiplus::Ok)
        return false;
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeDefault);
    gfx.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    // sRGB blending as on screen (HighQuality = gamma-corrected, lightens translucency)
    gfx.SetCompositingQuality(Gdiplus::CompositingQualityAssumeLinear);
    gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);

    Gdiplus::Metafile meta(hemf, FALSE);
    if (meta.GetLastStatus() != Gdiplus::Ok)
        return false;
    return gfx.DrawImage(&meta, Gdiplus::Rect(rc.left, rc.top, w, h)) == Gdiplus::Ok;
}

QByteArray hemfToBytes(HENHMETAFILE hemf)
{
    if (!hemf)
        return {};
    UINT sz = GetEnhMetaFileBits(hemf, 0, nullptr);
    if (sz == 0)
        return {};
    QByteArray bytes(static_cast<int>(sz), '\0');
    if (GetEnhMetaFileBits(hemf, sz, reinterpret_cast<LPBYTE>(bytes.data())) != sz)
        return {};

    // Post-process EMF+ Dual stream in-place (preserving exact byte offsets, nBytes & nRecords):
    //  1) Convert EmfPlusGetDC (0x4004, 12 bytes) -> EmfPlusComment (0x4003, 12 bytes) so EMF+
    //     readers (PowerPoint, Word, GDI+ Metafile) never replay raw GDI EMR_ALPHABLEND as
    //     unblended premultiplied RGB(205,205,205) and instead render true 32bpp EmfPlusDrawImage.
    //  2) Neutralize any thresholded down-level GDI BitBlt/StretchDIBits auto-generated inside
    //     [TGAB_BEG .. TGAB_END] so Win32 PlayEnhMetaFile renders only our exact EMR_ALPHABLEND.
    if (bytes.size() >= static_cast<int>(sizeof(ENHMETAHEADER))) {
        auto *raw = reinterpret_cast<BYTE *>(bytes.data());
        const size_t totalLen = static_cast<size_t>(bytes.size());
        size_t pos = 0;
        bool inGdipAlphaDrawImage = false;

        while (pos + 8 <= totalLen) {
            uint32_t recType = 0;
            uint32_t recSize = 0;
            std::memcpy(&recType, raw + pos, 4);
            std::memcpy(&recSize, raw + pos + 4, 4);
            if (recSize < 8 || (recSize % 4) != 0 || pos + recSize > totalLen)
                break;

            if (recType == EMR_GDICOMMENT && recSize >= 16) {
                uint32_t cbData = 0;
                uint32_t sig = 0;
                std::memcpy(&cbData, raw + pos + 8, 4);
                std::memcpy(&sig, raw + pos + 12, 4);

                if (cbData >= 8 && pos + 20 <= totalLen) {
                    if (std::memcmp(raw + pos + 12, "TGAB_BEG", 8) == 0)
                        inGdipAlphaDrawImage = true;
                    else if (std::memcmp(raw + pos + 12, "TGAB_END", 8) == 0)
                        inGdipAlphaDrawImage = false;
                }

                // 'EMF+' comment container (0x2B464D45)
                if (sig == 0x2B464D45u && cbData >= 16) {
                    const size_t empEnd = std::min<size_t>(pos + recSize, pos + 12 + cbData);
                    size_t empOff = pos + 16;
                    while (empOff + 12 <= empEnd) {
                        uint16_t empType = 0;
                        uint16_t empFlags = 0;
                        uint32_t empSize = 0;
                        uint32_t empDataSize = 0;
                        std::memcpy(&empType, raw + empOff, 2);
                        std::memcpy(&empFlags, raw + empOff + 2, 2);
                        std::memcpy(&empSize, raw + empOff + 4, 4);
                        std::memcpy(&empDataSize, raw + empOff + 8, 4);
                        if (empSize < 12 || (empSize % 4) != 0 || empOff + empSize > empEnd)
                            break;

                        if (empType == 0x4003u && empDataSize >= 8
                            && empOff + 20 <= empEnd) {
                            if (std::memcmp(raw + empOff + 12, "TGAB_BEG", 8) == 0)
                                inGdipAlphaDrawImage = true;
                            else if (std::memcmp(raw + empOff + 12, "TGAB_END", 8) == 0)
                                inGdipAlphaDrawImage = false;
                        } else if (empType == 0x4004u && empSize == 12 && empDataSize == 0) {
                            // EmfPlusGetDC -> EmfPlusComment (12-byte no-op)
                            const uint16_t noopComment = 0x4003u;
                            const uint16_t zeroFlags = 0u;
                            std::memcpy(raw + empOff, &noopComment, 2);
                            std::memcpy(raw + empOff + 2, &zeroFlags, 2);
                        }
                        empOff += empSize;
                    }
                }
            } else if (inGdipAlphaDrawImage && recSize >= 12) {
                if (recType == EMR_BITBLT || recType == EMR_STRETCHBLT
                    || recType == EMR_MASKBLT || recType == EMR_PLGBLT
                    || recType == EMR_SETDIBITSTODEVICE || recType == EMR_STRETCHDIBITS) {
                    const uint32_t commentType = EMR_GDICOMMENT;
                    const uint32_t cbData = recSize - 12;
                    std::memcpy(raw + pos, &commentType, 4);
                    std::memcpy(raw + pos + 8, &cbData, 4);
                    std::memset(raw + pos + 12, 0, cbData);
                }
            }

            if (recType == EMR_EOF)
                break;
            pos += recSize;
        }
    }

    return bytes;
}

HENHMETAFILE createHemfFromBytes(const QByteArray &emfBytes)
{
    if (emfBytes.isEmpty())
        return nullptr;
    return SetEnhMetaFileBits(static_cast<UINT>(emfBytes.size()),
                              reinterpret_cast<const BYTE *>(emfBytes.constData()));
}

QByteArray imageToDibBytes(const QImage &src)
{
    if (src.isNull() || src.width() <= 0 || src.height() <= 0)
        return {};
    QImage rgb(src.size(), QImage::Format_RGB32);
    if (rgb.isNull())
        return {};
    rgb.fill(Qt::white);
    {
        QPainter p(&rgb);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, true);
        // Pixel for pixel: drawImage(0, 0, src) draws a devicePixelRatio 1.5 image at 2/3 of
        // its pixel size, leaving the rest of the bitmap white.
        p.drawImage(QRect(QPoint(0, 0), src.size()), src);
    }

    const int w = rgb.width();
    const int h = rgb.height();
    const int64_t stride = int64_t(w) * 4;
    if (w <= 0 || h <= 0 || stride <= 0
        || stride > std::numeric_limits<int64_t>::max() / int64_t(h)) {
        return {};
    }
    const int64_t imageSize = stride * int64_t(h);
    const int64_t totalBytes = int64_t(sizeof(BITMAPINFOHEADER)) + imageSize;
    if (imageSize <= 0 || imageSize > int64_t(std::numeric_limits<DWORD>::max())
        || totalBytes <= 0 || totalBytes > int64_t(std::numeric_limits<int>::max())) {
        return {};
    }

    // devicePixelRatio > 1 (a grab on a scaled display): as many more pixels per inch
    const double rawDpr = double(src.devicePixelRatioF());
    const double dpr = (std::isfinite(rawDpr) && rawDpr > 1.0) ? std::min(rawDpr, 100.0) : 1.0;
    const double baseDpmX = (src.dotsPerMeterX() > 0) ? double(src.dotsPerMeterX()) : 3780.0;
    const double baseDpmY = (src.dotsPerMeterY() > 0) ? double(src.dotsPerMeterY()) : 3780.0;
    const int dpmX = static_cast<int>(std::clamp(
            std::round(baseDpmX * dpr), 1.0, double(std::numeric_limits<int>::max())));
    const int dpmY = static_cast<int>(std::clamp(
            std::round(baseDpmY * dpr), 1.0, double(std::numeric_limits<int>::max())));

    BITMAPINFOHEADER bih{};
    bih.biSize = sizeof(BITMAPINFOHEADER);
    bih.biWidth = w;
    bih.biHeight = h; // bottom-up for standard CF_DIB compatibility
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;
    bih.biSizeImage = static_cast<DWORD>(imageSize);
    bih.biXPelsPerMeter = dpmX;
    bih.biYPelsPerMeter = dpmY;

    QByteArray dib(static_cast<int>(totalBytes), '\0');
    std::memcpy(dib.data(), &bih, sizeof(BITMAPINFOHEADER));
    char *dst = dib.data() + sizeof(BITMAPINFOHEADER);
    for (int y = 0; y < h; ++y) {
        const uchar *scan = rgb.constScanLine(h - 1 - y);
        std::memcpy(dst + static_cast<size_t>(y) * static_cast<size_t>(stride), scan,
                    static_cast<size_t>(stride));
    }
    return dib;
}

OleRenderedGraph renderFromImage(const QImage &img)
{
    OleRenderedGraph out;
    QImage valid = img;
    if (valid.isNull() || valid.width() <= 0 || valid.height() <= 0) {
        valid = QImage(500, 375, QImage::Format_RGB32);
        valid.fill(Qt::white);
    }
    out.pixelSize = valid.size();
    out.dibBytes = imageToDibBytes(valid);

    // E6: the physical extent follows the image's own resolution. The fallback raster is
    // rendered at 300 dpi; assuming 96 dpi here made the pasted object ~3.1x too large.
    // A grab of a widget on a scaled display (QOpenGLWidget::grabFramebuffer() of a 3D graph at
    // 150 %) holds devicePixelRatio device pixels per logical pixel: its size on the page is the
    // logical size, not 1.5x that.
    const double dpr = std::max(1.0, double(valid.devicePixelRatioF()));
    const double dpiX =
            ((valid.dotsPerMeterX() > 0) ? valid.dotsPerMeterX() * 0.0254 : 96.0) * dpr;
    const double dpiY =
            ((valid.dotsPerMeterY() > 0) ? valid.dotsPerMeterY() * 0.0254 : 96.0) * dpr;
    const LONG widthHm = std::max(
            1000L, static_cast<LONG>(std::lround(valid.width() * 2540.0 / std::max(36.0, dpiX))));
    const LONG heightHm = std::max(
            1000L, static_cast<LONG>(std::lround(valid.height() * 2540.0 / std::max(36.0, dpiY))));
    out.extentHm = SIZEL{ widthHm, heightHm };

    if (!ensureGdiplusStarted())
        return out;

    out.emfBytes = recordEmfOfExtent(
            widthHm, heightHm, [&](Gdiplus::Graphics &gfx, const QSizeF &targetPx) {
                WinGdiEmfPaintDevice emfDev(&gfx, valid.size(), targetPx, 96, 96);
                QPainter painter(&emfDev);
                painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                                               | QPainter::SmoothPixmapTransform,
                                       true);
                painter.drawImage(QRect(0, 0, valid.width(), valid.height()), valid);
                painter.end();
            });
    return out;
}

OleRenderedGraph renderMultiLayer(MultiLayer *ml, Graph *singleLayer, bool includeDibClipboard)
{
    if (!ml && !singleLayer)
        return renderFromImage(QImage());

    // Shared with every other export path (MultiLayer.h): the metafile is drawn at 100 %.
    ScopedUnzoomForExport unzoomGuard(ml ? ml : (singleLayer ? singleLayer->multiLayerParent() : nullptr));

    QRect mlLayersRect;
    if (!singleLayer && ml) {
        if (ml->pageUnit() != MultiLayer::UnitPx && ml->canvasWidget()
            && !ml->canvasWidget()->rect().isEmpty()) {
            mlLayersRect = ml->canvasWidget()->rect();
        } else {
            QWidgetList gl = ml->graphPtrs();
            for (int i = 0; i < gl.count(); ++i) {
                Graph *gr = qobject_cast<Graph *>(gl.at(i));
                if (gr && gr->plotWidget())
                    mlLayersRect = mlLayersRect.united(QRect(gr->pos(), gr->plotWidget()->size()));
            }
            if (!mlLayersRect.isEmpty()) {
                mlLayersRect.adjust(-ml->leftMargin(), -ml->topMargin(), ml->rightMargin(),
                                    ml->bottomMargin());
            }
        }
        if (ml->panelLabelsEnabled()) {
            const QRect lblRect = ml->panelLabelsBoundingRect();
            if (!lblRect.isEmpty())
                mlLayersRect = mlLayersRect.united(lblRect);
        }
    }

    QSize pxSize = singleLayer && singleLayer->plotWidget()
            ? singleLayer->plotWidget()->size()
            : (!mlLayersRect.isEmpty()
                       ? mlLayersRect.size()
                       : (ml && ml->canvasWidget() ? ml->canvasWidget()->size() : QSize(500, 500)));
    if (pxSize.width() < 50 || pxSize.height() < 50)
        pxSize = QSize(500, 500);

    const MultiLayer *ownerMl =
            ml ? ml : (singleLayer ? singleLayer->multiLayerParent() : nullptr);
    const double zoom = ownerMl ? std::max(0.1, ownerMl->pageZoom()) : 1.0;
    const bool hasPhysicalPage = (!singleLayer && ml && ml->pageUnit() != MultiLayer::UnitPx);

    LONG widthHm = 15000L;
    LONG heightHm = 11250L;
    double logicalBaseDpiX = 96.0;
    double logicalBaseDpiY = 96.0;
    if (hasPhysicalPage) {
        auto toHm = [](double val, MultiLayer::PageUnit u) -> LONG {
            double hm = val * 100.0;
            switch (u) {
            case MultiLayer::UnitMm:
                hm = val * 100.0;
                break;
            case MultiLayer::UnitCm:
                hm = val * 1000.0;
                break;
            case MultiLayer::UnitInch:
                hm = val * 2540.0;
                break;
            case MultiLayer::UnitPx:
            default:
                hm = (val / 96.0) * 2540.0;
                break;
            }
            return std::max(1000L, static_cast<LONG>(std::lround(hm)));
        };
        widthHm = toHm(ml->pageWidthPhysical(), ml->pageUnit());
        heightHm = toHm(ml->pageHeightPhysical(), ml->pageUnit());
        // If panel labels expanded mlLayersRect beyond the nominal canvas page rect, expand the
        // physical HIMETRIC extent proportionally so PowerPoint does not clip or squash the labels.
        const QRect basePhysicalRect = (ml->canvasWidget() && !ml->canvasWidget()->rect().isEmpty())
                ? ml->canvasWidget()->rect()
                : mlLayersRect;
        if (!basePhysicalRect.isEmpty() && !mlLayersRect.isEmpty()
            && mlLayersRect != basePhysicalRect) {
            if (basePhysicalRect.width() > 0 && mlLayersRect.width() > basePhysicalRect.width()) {
                widthHm = std::max(1000L,
                                   static_cast<LONG>(std::lround(double(widthHm)
                                                                 * double(mlLayersRect.width())
                                                                 / double(basePhysicalRect.width()))));
            }
            if (basePhysicalRect.height() > 0 && mlLayersRect.height() > basePhysicalRect.height()) {
                heightHm = std::max(
                        1000L,
                        static_cast<LONG>(std::lround(double(heightHm)
                                                      * double(mlLayersRect.height())
                                                      / double(basePhysicalRect.height()))));
            }
        }
    } else {
        const double unitPxDpi = 96.0;
        logicalBaseDpiX = unitPxDpi;
        logicalBaseDpiY = unitPxDpi;
        const double unzoomedW = double(pxSize.width()) / zoom;
        const double unzoomedH = double(pxSize.height()) / zoom;
        widthHm = std::max(1000L, static_cast<LONG>(std::lround(unzoomedW * 2540.0 / unitPxDpi)));
        heightHm = std::max(1000L, static_cast<LONG>(std::lround(unzoomedH * 2540.0 / unitPxDpi)));
    }

    OleRenderedGraph out;
    out.pixelSize = pxSize;
    out.extentHm = SIZEL{ widthHm, heightHm };
    QImage raster;
    auto renderFallbackRaster = [&]() -> const QImage & {
        if (!raster.isNull())
            return raster;
        constexpr int kDibFallbackDpi = 300;
        double dibScale = double(kDibFallbackDpi) / std::max(36.0, logicalBaseDpiX * zoom);
        const double maxLogicalSide = double(std::max(pxSize.width(), pxSize.height()));
        if (maxLogicalSide * dibScale > 3600.0)
            dibScale = std::max(1.0, 3600.0 / maxLogicalSide);
        const QSize dibSize(
                std::max(50, static_cast<int>(std::lround(pxSize.width() * dibScale))),
                std::max(50, static_cast<int>(std::lround(pxSize.height() * dibScale))));

        raster = QImage(dibSize, QImage::Format_ARGB32);
        raster.fill(Qt::white);
        const int paintDpmX =
                static_cast<int>(std::lround(std::max(36.0, logicalBaseDpiX * zoom) / 0.0254));
        const int paintDpmY =
                static_cast<int>(std::lround(std::max(36.0, logicalBaseDpiY * zoom) / 0.0254));
        raster.setDotsPerMeterX(paintDpmX);
        raster.setDotsPerMeterY(paintDpmY);
        {
            QPainter rp(&raster);
            rp.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                                      | QPainter::SmoothPixmapTransform,
                              true);
            if (singleLayer) {
                rp.scale(double(dibSize.width()) / double(pxSize.width()),
                         double(dibSize.height()) / double(pxSize.height()));
                singleLayer->exportPainter(rp, false, QRect(QPoint(0, 0), pxSize), pxSize);
            } else if (ml) {
                ml->exportPainter(rp, false, mlLayersRect, dibSize);
            }
            rp.end();
        }
        const int dpm = static_cast<int>(std::lround(double(kDibFallbackDpi) / 0.0254));
        raster.setDotsPerMeterX(dpm);
        raster.setDotsPerMeterY(dpm);
        return raster;
    };

    if (includeDibClipboard) {
        out.dibBytes = imageToDibBytes(renderFallbackRaster());
    }

    if (!ensureGdiplusStarted())
        return renderFromImage(renderFallbackRaster());

    out.emfBytes = recordEmfOfExtent(
            widthHm, heightHm, [&](Gdiplus::Graphics &gfx, const QSizeF &targetPx) {
                const int emfLogicalDpiX =
                        std::max(36, static_cast<int>(std::lround(logicalBaseDpiX * zoom)));
                const int emfLogicalDpiY =
                        std::max(36, static_cast<int>(std::lround(logicalBaseDpiY * zoom)));
                WinGdiEmfPaintDevice emfDev(&gfx, pxSize, targetPx, emfLogicalDpiX, emfLogicalDpiY);
                QPainter vp(&emfDev);
                vp.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                                          | QPainter::SmoothPixmapTransform,
                                  true);
                if (singleLayer) {
                    // D3-6: do not force an opaque white backdrop. Use the layer's own
                    // background; if that is transparent, fall back to the owning page
                    // background; if that is transparent too, keep the EMF transparent.
                    QColor singleBg;
                    if (const Plot *lp = singleLayer->plotWidget())
                        singleBg = lp->paletteBackgroundColor();
                    if (!singleBg.isValid() || singleBg.alpha() == 0) {
                        singleBg = ownerMl ? ownerMl->pageBackgroundColor() : QColor();
                        if (ownerMl && !singleBg.isValid())
                            singleBg = QColor(Qt::white);
                    }
                    if (singleBg.isValid() && singleBg.alpha() > 0)
                        vp.fillRect(QRect(QPoint(0, 0), pxSize), singleBg);
                    singleLayer->exportPainter(vp, false, QRect(QPoint(0, 0), pxSize), pxSize);
                } else if (ml) {
                    ml->exportPainter(vp, false, mlLayersRect, pxSize);
                }
                vp.end();
            });
    if (out.emfBytes.isEmpty())
        return renderFromImage(renderFallbackRaster());
    return out;
}

} // namespace SciDAVisEmf

#endif // Q_OS_WIN

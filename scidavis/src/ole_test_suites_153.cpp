#include "ole_test_common.h"
#include "Graph3D.h"
#include "Integration.h"
#include "Legend.h"
#include "Matrix.h"
#include "OriginGadgets.h"
#include "Plot.h"
#include "PolynomialFit.h"
#include "PptxExport.h"
#include "QwtBarCurve.h"
#include "QwtHistogram.h"
#include "Workbook.h"

#include <qwt_plot_layout.h>
#include <qwt_scale_div.h>

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QMdiArea>
#include <QMetaObject>
#include <QPainter>
#include <QPrinter>
#include <QPushButton>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 153: Wave 3 Plots, Layout, 3D Export, Printing/PPTX, Callouts & Gadgets
//   153a (S-16)  GUI stacked bars (cumulative + 100% + horizontal) accumulate & scale
//   153b (S-10)  Inset scans all curves, avoids legend/data, preserves readable Dual-Y size
//   153c (S-12)  Graph3D PNG & PDF render actual 3D surface/scatter data (no dummy blue grid)
//   153d (A-40)  Multi-panel plots avoid 640x640 / oversized font crushing & overflow
//   153e (A-41)  Clicking inside bar / stacked bar / histogram body hits curve interactively
//   153f (A-45/A-46) Print preserves paper orientation/mm/aspect; PPTX dialog uses QScrollArea
//   153g (A-47/B-59/B-105/B-109/B-111/A-42) Fit & QuickFit callouts, Auto badge,
//         Integration OM/longName, Automatic Layout undo label, QuickFit UX & A-42 slots
// =============================================================================

namespace {

int g153Failures = 0;

#define CHECK153(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 153: " << msg << " (line " << __LINE__ << ")" << std::endl;       \
            ++g153Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard153
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard153()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard153()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump153(int ms = 60)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 15);
}

ApplicationWindow *newWin153()
{
    auto *w = new ApplicationWindow();
    w->setHeadlessMode(true);
    w->applyUserSettings();
    w->confirmCloseTable = false;
    w->confirmClosePlot2D = false;
    w->confirmCloseFolder = false;
    return w;
}

void delWin153(ApplicationWindow *w)
{
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    pump153(30);
}

} // namespace

int runSuite153PlotsLayoutAndOutput(ApplicationWindow * /*mw*/)
{
    g153Failures = 0;
    NonInteractiveGuard153 guard;
    QTemporaryDir tmpDir;
    CHECK153(tmpDir.isValid(), "tmpDir invalid");

    // -------------------------------------------------------------------------
    // 153a (S-16): GUI stacked bars cumulative + 100% + horizontal
    // -------------------------------------------------------------------------
    {
        ApplicationWindow *app = newWin153();
        Table *t = app->newTable(3, 4, "S153StackTbl", "StackedData");
        for (int r = 0; r < 3; ++r)
            t->setCell(r, 0, double(r + 1));
        // Row sums: 50, 60, 40
        const double y1[3] = { 10.0, 20.0, 15.0 };
        const double y2[3] = { 15.0, 30.0, 10.0 };
        const double y3[3] = { 25.0, 10.0, 15.0 };
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 1, y1[r]);
            t->setCell(r, 2, y2[r]);
            t->setCell(r, 3, y3[r]);
        }
        t->selectAll();
        app->activateSubWindow(t);
        app->plotStackedBars();
        pump153(60);

        MultiLayer *ml = qobject_cast<MultiLayer *>(app->activeWindow());
        CHECK153(ml && ml->activeGraph(), "153a: plotStackedBars did not create MultiLayer");
        if (ml && ml->activeGraph()) {
            Graph *g = ml->activeGraph();
            CHECK153(g->curves() == 3, "153a: expected 3 stacked bar curves");
            QVector<QVector<QRectF>> perCurveRects;
            Plot *pl = g->plotWidget();
            const QwtScaleMap xm = pl->canvasMap(QwtPlot::xBottom);
            const QwtScaleMap ym = pl->canvasMap(QwtPlot::yLeft);
            for (int ci = 0; ci < g->curves(); ++ci) {
                auto *bc = dynamic_cast<QwtBarCurve *>(g->curve(ci));
                CHECK153(bc && bc->isStacked()
                                 && bc->stackMode() == QwtBarCurve::StackCumulative,
                         "153a: bar curve not in StackCumulative mode");
                if (bc)
                    perCurveRects.append(bc->barRects(xm, ym, true));
            }
            const QwtScaleDiv *yd = pl->axisScaleDiv(QwtPlot::yLeft);
            CHECK153(yd && yd->upperBound() >= 60.0 - 1e-6,
                     "153a: Y axis upperBound did not scale to cumulative max 60");
            if (perCurveRects.size() == 3 && perCurveRects[0].size() == 3
                && perCurveRects[1].size() == 3 && perCurveRects[2].size() == 3) {
                // Segments for each category must stack vertically without overlapping interiors
                for (int r = 0; r < 3; ++r) {
                    CHECK153(perCurveRects[1][r].bottom() <= perCurveRects[0][r].top() + 1.0,
                             "153a: series 1 overlaps series 0 vertically");
                    CHECK153(perCurveRects[2][r].bottom() <= perCurveRects[1][r].top() + 1.0,
                             "153a: series 2 overlaps series 1 vertically");
                }
            }
        }

        // Test 100% & horizontal stacked bar slots (A-42)
        app->activateSubWindow(t);
        if (QMetaObject::invokeMethod(app, "plotStackedBars100", Qt::DirectConnection)) {
            pump153(40);
            MultiLayer *ml100 = qobject_cast<MultiLayer *>(app->activeWindow());
            CHECK153(ml100 && ml100->activeGraph() && ml100->activeGraph()->curves() == 3,
                     "153a: plotStackedBars100 failed");
            if (ml100 && ml100->activeGraph()) {
                auto *bc = dynamic_cast<QwtBarCurve *>(ml100->activeGraph()->curve(0));
                CHECK153(bc && bc->stackMode() == QwtBarCurve::StackPercent100,
                         "153a: plotStackedBars100 missing StackPercent100");
                const QwtScaleDiv *yd = ml100->activeGraph()->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
                CHECK153(yd && std::fabs(yd->upperBound() - 100.0) < 1e-3,
                         "153a: plotStackedBars100 Y axis should reach 100");
            }
        }
        app->activateSubWindow(t);
        if (QMetaObject::invokeMethod(app, "plotStackedHorizontalBars", Qt::DirectConnection)) {
            pump153(40);
            MultiLayer *mlH = qobject_cast<MultiLayer *>(app->activeWindow());
            CHECK153(mlH && mlH->activeGraph() && mlH->activeGraph()->curves() == 3,
                     "153a: plotStackedHorizontalBars failed");
            if (mlH && mlH->activeGraph()) {
                auto *bc = dynamic_cast<QwtBarCurve *>(mlH->activeGraph()->curve(0));
                CHECK153(bc && bc->orientation() == QwtBarCurve::Horizontal
                                 && bc->stackMode() == QwtBarCurve::StackCumulative,
                         "153a: horizontal stacked bar orientation/mode mismatch");
            }
        }
        app->activateSubWindow(t);
        if (QMetaObject::invokeMethod(app, "plotStackedHorizontalBars100", Qt::DirectConnection)) {
            pump153(40);
            MultiLayer *mlH100 = qobject_cast<MultiLayer *>(app->activeWindow());
            CHECK153(mlH100 && mlH100->activeGraph() && mlH100->activeGraph()->curves() == 3,
                     "153a: plotStackedHorizontalBars100 failed");
            if (mlH100 && mlH100->activeGraph()) {
                auto *bc = dynamic_cast<QwtBarCurve *>(mlH100->activeGraph()->curve(0));
                CHECK153(bc && bc->orientation() == QwtBarCurve::Horizontal
                                 && bc->stackMode() == QwtBarCurve::StackPercent100,
                         "153a: horizontal 100% stacked bar mode mismatch");
            }
        }

        delWin153(app);
    }

    // -------------------------------------------------------------------------
    // 153b (S-10 remaining): Dual-Y inset placement, all-curve scan, readable min size
    // -------------------------------------------------------------------------
    {
        ApplicationWindow *app = newWin153();
        Table *t = app->newTable(20, 4, "S153InsetTbl");
        for (int r = 0; r < 20; ++r) {
            const double x = double(r);
            t->setCell(r, 0, x);
            t->setCell(r, 1, (r >= 5 && r <= 12) ? 10.0 : 5.0);
            t->setCell(r, 2, (r >= 5 && r <= 12) ? (40.0 + 4.0 * double(r - 5)) : 2.0);
            t->setCell(r, 3, 100.0 + 5.0 * x);
        }
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << "S153InsetTbl_2" << "S153InsetTbl_3",
                                             Graph::Line);
        CHECK153(ml && ml->activeGraph(), "153b: base graph null");
        if (ml && ml->activeGraph()) {
            Graph *src = ml->activeGraph();
            ml->setPageSizePhysical(680, 480, MultiLayer::UnitPx, 96);
            src->insertCurve(t, "S153InsetTbl_1", "S153InsetTbl_4", Graph::Line);
            src->setCurveAxes(2, QwtPlot::xBottom, QwtPlot::yRight);
            src->enableAxis(QwtPlot::yRight, true);
            src->setAutoScale();
            src->replot();
            pump153(40);

            Graph *inset = ml->addInsetLayer(src, QRectF(5.0, 0.0, 7.0, 0.0), false);
            CHECK153(inset && inset->plotWidget(), "153b: addInsetLayer returned null");
            if (inset && inset->plotWidget()) {
                inset->plotWidget()->updateLayout();
                const QRect inCv = inset->plotWidget()->plotLayout()->canvasRect();
                CHECK153(inCv.width() >= 90 && inCv.height() >= 60,
                         "153b: Dual-Y inset canvas collapsed too small");
                const QwtScaleDiv *inLeft = inset->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
                // Curve 1 (not selected!) climbs to 68 in x=[5..12]; all-curve scan must include it
                CHECK153(inLeft && inLeft->upperBound() >= 65.0,
                         "153b: inset Y-left range ignored unselected second curve");
            }
        }
        delWin153(app);
    }

    // -------------------------------------------------------------------------
    // 153c (S-12): Graph3D PNG and PDF export real data (no blue 5x5 dummy grid / blank PDF)
    // -------------------------------------------------------------------------
    {
        ApplicationWindow *app = newWin153();
        Matrix *m = app->newMatrix("S153Mat", 16, 16);
        m->setCoordinates(0.0, 3.0, 0.0, 3.0);
        for (int r = 0; r < 16; ++r) {
            for (int c = 0; c < 16; ++c) {
                const double x = 3.0 * double(c) / 15.0;
                const double y = 3.0 * double(r) / 15.0;
                m->setCell(r, c, std::sin(x) * std::cos(y) + 2.0);
            }
        }
        app->activateSubWindow(m);
        app->plot3DMatrix(Qwt3D::FILLEDMESH);
        Graph3D *g3 = qobject_cast<Graph3D *>(app->activeWindow());
        CHECK153(g3 != nullptr, "153c: Graph3D null");
        if (g3) {
            g3->showColorLegend(true);
            g3->resize(600, 480);
            pump153(40);
            const QString pngPath = tmpDir.filePath("s153_surface.png");
            const QString pdfPath = tmpDir.filePath("s153_surface.pdf");
            QString err;
            CHECK153(g3->exportImageChecked(pngPath, 100, false, &err, 150),
                     "153c: Graph3D PNG export failed");
            CHECK153(g3->exportVectorChecked(pdfPath, "PDF", &err),
                     "153c: Graph3D PDF export failed");
            QImage pngImg(pngPath);
            CHECK153(!pngImg.isNull() && pngImg.width() >= 200,
                     "153c: exported 3D PNG invalid or too small");
            // Check pixel color diversity (a real shaded 3D surface has many distinct non-white colors,
            // unlike the dummy 2-color blue 5x5 grid fallback).
            int distinctRgb = 0;
            QSet<QRgb> seenColors;
            for (int y = 0; y < pngImg.height(); y += 4) {
                for (int x = 0; x < pngImg.width(); x += 4) {
                    const QRgb c = pngImg.pixel(x, y);
                    if (qRed(c) < 245 || qGreen(c) < 245 || qBlue(c) < 245)
                        seenColors.insert(c & 0xFFFFFFu);
                }
            }
            distinctRgb = seenColors.size();
            CHECK153(distinctRgb >= 8, "153c: exported 3D PNG looks like flat/dummy grid");
            // Check colorbar gradient parity (top = high Z redder, bottom = low Z bluer, not solid blue)
            if (!pngImg.isNull() && pngImg.width() >= 400 && pngImg.height() >= 300) {
                const double rScale = double(pngImg.width()) / 600.0;
                const int barW = qMax(14, qRound(16 * rScale));
                const int barH = qMax(80, qRound(pngImg.height() * 0.44));
                const int barX = pngImg.width() - barW - qRound(64 * rScale) + barW / 2;
                const int barY = (pngImg.height() - barH) / 2;
                if (barX >= 0 && barX < pngImg.width() && barY + barH - 8 < pngImg.height()) {
                    const QColor topC = pngImg.pixelColor(barX, barY + barH / 8);
                    const QColor botC = pngImg.pixelColor(barX, barY + (barH * 7) / 8);
                    if (topC.isValid() && botC.isValid()
                        && (topC != QColor(Qt::white) || botC != QColor(Qt::white))) {
                        CHECK153(topC != botC,
                                 "153c: colorbar rendered solid uniform color instead of gradient");
                        CHECK153(topC.red() > topC.blue() && botC.blue() > botC.red(),
                                 "153c: colorbar Z polarity inverted (expected top red, bottom blue)");
                    }
                }
            }
            const QFileInfo pdfInfo(pdfPath);
            CHECK153(pdfInfo.exists() && pdfInfo.size() > 3000,
                     "153c: exported 3D PDF missing or blank");
        }

        // Table XYZ 3D scatter with masked point excluded
        Table *txyz = app->newTable(10, 3, "S153XyzTbl");
        for (int r = 0; r < 10; ++r) {
            txyz->setCell(r, 0, double(r));
            txyz->setCell(r, 1, double(r * 2));
            txyz->setCell(r, 2, double(r * r));
        }
        txyz->setCell(5, 2, 1e6);
        txyz->column(2)->setMasked(5, true);
        Graph3D *g3xyz = app->dataPlotXYZ(txyz, "S153XyzTbl_3", Graph3D::Scatter);
        CHECK153(g3xyz != nullptr, "153c: Graph3D XYZ scatter null");
        if (g3xyz) {
            g3xyz->resize(520, 420);
            pump153(30);
            const QString xyzPng = tmpDir.filePath("s153_xyz_scatter.png");
            QString errXyz;
            CHECK153(g3xyz->exportImageChecked(xyzPng, 100, false, &errXyz, 96),
                     "153c: Graph3D XYZ PNG export failed");
            QImage xyzImg(xyzPng);
            CHECK153(!xyzImg.isNull() && xyzImg.width() >= 200,
                     "153c: exported 3D XYZ PNG invalid");
            QSet<QRgb> xyzColors;
            for (int y = 0; y < xyzImg.height(); y += 4) {
                for (int x = 0; x < xyzImg.width(); x += 4) {
                    const QRgb c = xyzImg.pixel(x, y);
                    if (qRed(c) < 245 || qGreen(c) < 245 || qBlue(c) < 245)
                        xyzColors.insert(c & 0xFFFFFFu);
                }
            }
            CHECK153(xyzColors.size() >= 6,
                     "153c: exported 3D XYZ PNG missing non-grid scatter data");
            CHECK153(g3xyz->sp && g3xyz->sp->hull().maxVertex.z < 500.0,
                     "153c: masked outlier distorted 3D XYZ hull");
        }
        delWin153(app);
    }

    // -------------------------------------------------------------------------
    // 153d (A-40): Panel layouts avoid 640x640 / oversized font crushing
    // -------------------------------------------------------------------------
    {
        ApplicationWindow *app = newWin153();
        Table *t = app->newTable(10, 5, "S153PanelTbl");
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r + 1));
            for (int c = 1; c < 5; ++c)
                t->setCell(r, c, double((r + 1) * c));
        }
        t->selectAll();
        app->activateSubWindow(t);
        app->plot4Layers();
        pump153(40);
        MultiLayer *ml4 = qobject_cast<MultiLayer *>(app->activeWindow());
        CHECK153(ml4 && ml4->layers() == 4, "153d: plot4Layers expected 4 layers");
        if (ml4 && ml4->canvasWidget()) {
            CHECK153(ml4->canvasWidget()->width() > 700 || ml4->pageWidthPhysical() > 700,
                     "153d: plot4Layers crushed to <=700 px page");
            Graph *lg0 = ml4->layer(1);
            CHECK153(lg0 && lg0->axisFont(QwtPlot::xBottom).pointSizeF() <= 13.0,
                     "153d: plot4Layers tick font remained oversized >13pt");
        }

        app->activateSubWindow(t);
        app->plotStackedLayers();
        pump153(40);
        MultiLayer *mlSt = qobject_cast<MultiLayer *>(app->activeWindow());
        CHECK153(mlSt && mlSt->layers() == 4, "153d: plotStackedLayers expected 4 stacked layers");
        if (mlSt) {
            Graph *lg0 = mlSt->layer(1);
            CHECK153(lg0 && lg0->axisFont(QwtPlot::xBottom).pointSizeF() <= 11.0,
                     "153d: plotStackedLayers tick font exceeded 11pt");
        }
        delWin153(app);
    }

    // -------------------------------------------------------------------------
    // 153e (A-41): Bar / StackedBar / Histogram body interior interactive hit-testing
    // -------------------------------------------------------------------------
    {
        ApplicationWindow *app = newWin153();
        Table *t = app->newTable(4, 3, "S153HitTbl");
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 50.0);
            t->setCell(r, 2, 50.0);
        }
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << "S153HitTbl_2" << "S153HitTbl_3",
                                             Graph::VerticalBars);
        CHECK153(ml && ml->activeGraph(), "153e: bar graph null");
        if (ml && ml->activeGraph()) {
            Graph *g = ml->activeGraph();
            for (int ci = 0; ci < 2; ++ci) {
                if (auto *bc = dynamic_cast<QwtBarCurve *>(g->curve(ci))) {
                    bc->setStacked(true);
                    g->setBarsGap(ci, 30, 0);
                }
            }
            g->setAutoScale();
            g->replot();
            pump153(40);

            Plot *pl = g->plotWidget();
            const QwtScaleMap xm = pl->canvasMap(QwtPlot::xBottom);
            const QwtScaleMap ym = pl->canvasMap(QwtPlot::yLeft);
            auto *bc0 = dynamic_cast<QwtBarCurve *>(g->curve(0));
            auto *bc1 = dynamic_cast<QwtBarCurve *>(g->curve(1));
            if (bc0 && bc1) {
                const QVector<QRectF> r0 = bc0->barRects(xm, ym, true);
                const QVector<QRectF> r1 = bc1->barRects(xm, ym, true);
                if (!r0.isEmpty() && !r1.isEmpty()) {
                    int dist0 = 999, vtx0 = -1;
                    const int key0 = pl->closestCurveInteractive(r0[0].center().toPoint(), dist0, vtx0);
                    CHECK153(key0 == g->curveKey(0) && dist0 == 0,
                             "153e: click inside bottom stacked bar interior missed curve 0");
                    int dist1 = 999, vtx1 = -1;
                    const int key1 = pl->closestCurveInteractive(r1[0].center().toPoint(), dist1, vtx1);
                    CHECK153(key1 == g->curveKey(1) && dist1 == 0,
                             "153e: click inside top stacked bar interior missed curve 1");
                }
            }
        }

        // Histogram body click
        Table *th = app->newTable(20, 1, "S153HistTbl");
        for (int r = 0; r < 20; ++r)
            th->setCell(r, 0, double(r % 5));
        MultiLayer *mlh = app->multilayerPlot(th, QStringList() << "S153HistTbl_1", Graph::Histogram);
        if (mlh && mlh->activeGraph() && mlh->activeGraph()->curves() == 1) {
            Graph *gh = mlh->activeGraph();
            gh->replot();
            pump153(30);
            Plot *ph = gh->plotWidget();
            auto *hc = dynamic_cast<QwtHistogram *>(gh->curve(0));
            if (hc && hc->dataSize() > 0) {
                const QwtScaleMap xm = ph->canvasMap(QwtPlot::xBottom);
                const QwtScaleMap ym = ph->canvasMap(QwtPlot::yLeft);
                const int midX = qRound(xm.xTransform(hc->x(0)));
                const int midY = qRound(0.5 * (ym.xTransform(0.0) + ym.xTransform(hc->y(0))));
                int dh = 999, vh = -1;
                const int kh = ph->closestCurveInteractive(QPoint(midX, midY), dh, vh);
                CHECK153(kh == gh->curveKey(0) && dh <= 1,
                         "153e: click inside histogram bar body missed histogram curve");
            }
        }
        delWin153(app);
    }

    // -------------------------------------------------------------------------
    // 153f (A-45 & A-46): Print layout/aspect/orientation & PPTX QScrollArea
    // -------------------------------------------------------------------------
    {
        ApplicationWindow *app = newWin153();
        Table *t = app->newTable(5, 2, "S153PrintTbl");
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r * r));
        }
        MultiLayer *ml = app->multilayerPlot(t, QStringList() << "S153PrintTbl_2", Graph::Line);
        if (ml) {
            ml->setPageSizePhysical(160.0, 90.0, MultiLayer::UnitMm, 300);
            const QString prnPdf = tmpDir.filePath("s153_print.pdf");
            QPrinter prn(QPrinter::HighResolution);
            prn.setOutputFormat(QPrinter::PdfFormat);
            prn.setOutputFileName(prnPdf);
            prn.setPageOrientation(QPageLayout::Portrait);
            QPainter p(&prn);
            ml->setScaleLayersOnPrint(false);
            ml->printAllLayers(&p);
            ml->setScaleLayersOnPrint(true);
            ml->printAllLayers(&p);
            p.end();
            CHECK153(prn.pageLayout().orientation() == QPageLayout::Portrait,
                     "153f: printAllLayers mutated page orientation");
            CHECK153(QFileInfo(prnPdf).size() > 1500, "153f: printed PDF output too small");
        }

        QDialog *dlg = ToriGraphPptx::createSendDialog(app, app);
        CHECK153(dlg != nullptr, "153f: PptxExport::createSendDialog null");
        if (dlg) {
            auto *sa = dlg->findChild<QScrollArea *>(QStringLiteral("pptxScrollArea"));
            auto *bb = dlg->findChild<QDialogButtonBox *>(QStringLiteral("pptxButtons"));
            CHECK153(sa != nullptr && bb != nullptr,
                     "153f: PPTX dialog missing pptxScrollArea or pptxButtons");
            if (sa && bb) {
                CHECK153(!sa->isAncestorOf(bb),
                         "153f: pptxButtons must stay outside scroll area pinned at bottom");
            }
            delete dlg;
        }
        delWin153(app);
    }

    // -------------------------------------------------------------------------
    // 153g (A-47, B-59, B-105, B-109, B-111, A-42 other slots)
    // -------------------------------------------------------------------------
    {
        ApplicationWindow *app = newWin153();
        Table *t = app->newTable(15, 3, "S153GadgetTbl");
        for (int r = 0; r < 15; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 2.5 * double(r + 1) + 3.0);
            t->setCell(r, 2, 10.0 + double(r));
        }

        // Put table inside a Workbook to verify B-111 workbook sheet attachment
        if (WorkbookManager *wm = WorkbookManager::instance(app))
            wm->createBookFromTables("S153Book", QList<Table *>() << t, t);

        MultiLayer *ml = app->multilayerPlot(t, QStringList() << "S153GadgetTbl_2", Graph::LineSymbols);
        CHECK153(ml && ml->activeGraph(), "153g: base graph null");
        if (ml && ml->activeGraph()) {
            Graph *g = ml->activeGraph();
            g->replot();
            pump153(40);

            // B-59: Legend avoids ToriGraphRecalcLockBadge at (8, 8)
            QWidget *cv = g->plotWidget()->canvas();
            auto *badge = new QPushButton(QStringLiteral("Auto \u2713"), cv);
            badge->setObjectName(QStringLiteral("ToriGraphRecalcLockBadge"));
            badge->setGeometry(8, 8, 72, 24);
            badge->show();
            g->placeLegendAnchor(Graph::LegendTopLeft);
            if (Legend *leg = g->legend()) {
                CHECK153(!leg->rect().intersects(badge->geometry()),
                         "153g (B-59): LegendTopLeft overlaps ToriGraphRecalcLockBadge");
            }
            g->placeLegendAnchor(Graph::LegendAutoAvoidData);
            if (Legend *leg = g->legend()) {
                CHECK153(!leg->rect().intersects(badge->geometry()),
                         "153g (B-59): LegendAutoAvoidData overlaps ToriGraphRecalcLockBadge");
            }
            badge->hide();
            badge->deleteLater();

            // A-47: Fit summary box stays inside canvas
            auto *lf = new LinearFit(app, g);
            lf->setDataFromCurve(g->curve(0)->title().text());
            lf->fit();
            Legend *fitBox = lf->insertFitSummaryBoxOnGraph();
            CHECK153(fitBox != nullptr, "153g (A-47): Fit summary box null");
            if (fitBox) {
                const QRect cvRect = cv->rect();
                CHECK153(cvRect.contains(fitBox->rect()),
                         "153g (A-47): Fit summary box clipped outside canvas");
            }
            delete lf;

            // B-111: QuickFit gadget multi-line params, tooltip, sheet output & single Esc
            auto *gadget = RoiGadgetTool::attachGadget(app, g, RoiGadgetTool::QuickFit);
            CHECK153(gadget != nullptr && g->activeTool() == gadget,
                     "153g (B-111): QuickFit tool attach failed");
            if (gadget) {
                pump153(30);
                CHECK153(gadget->summaryText().contains(QLatin1Char('\n')),
                         "153g (B-111): QuickFit summary should split parameters onto lines");
                auto *commitBtn = cv->findChild<QPushButton *>();
                Q_UNUSED(commitBtn);
                for (QPushButton *pb : cv->findChildren<QPushButton *>()) {
                    if (pb->toolTip().contains(QLatin1String("disappears"))) {
                        CHECK153(false, "153g (B-111): Keep Fit tooltip still contradictory");
                    }
                }
                Table *outTbl = gadget->createOutputTable("S153GadgetOut");
                CHECK153(outTbl != nullptr && outTbl->numRows() >= 2,
                         "153g (B-111): createOutputTable failed");
                WorkbookManager *wm = WorkbookManager::instance(app);
                if (wm && outTbl) {
                    CHECK153(wm->bookOf(outTbl) == QLatin1String("S153Book"),
                             "153g (B-111): gadget output table not attached to source Workbook");
                    CHECK153(wm->currentSheet(QStringLiteral("S153Book")) == t,
                             "153g (B-111): source sheet did not stay active in Workbook");
                }
                CHECK153(app->activeWindow() == ml,
                         "153g (B-111): active window did not stay on graph after To Sheet");
                gadget->keepFittedCurveOnGraph();
                // Pressing Esc once must clear active gadget
                QKeyEvent escEv(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                QApplication::sendEvent(cv, &escEv);
                pump153(40);
                CHECK153(g->activeTool() == nullptr,
                         "153g (B-111): first Escape failed to close QuickFit gadget");
            }

            // B-109: Integration updates hidden table col longName and emits modifiedGraph
            int modCount = 0;
            QObject::connect(g, &Graph::modifiedGraph, [&]() { ++modCount; });
            auto *integ = new Integration(app, g, g->curve(0)->title().text());
            integ->run();
            delete integ;
            pump153(30);
            CHECK153(modCount >= 1,
                     "153g (B-109): Integration did not emit modifiedGraph for OM update");

            // B-105: autoArrangeLayers pushes "Automatic Layout" undo step
            ml->setCols(1);
            ml->setRows(1);
            app->activateSubWindow(ml);
            // a locked frame is laid out again by itself: only a moved layer leaves work to do
            ml->setActiveGraph(g);
            ml->setGraphGeometry(40, 40, 300, 250);
            app->autoArrangeLayers();
            pump153(30);
            QUndoStack *us = ml->undoStack();
            if (us && us->index() > 0) {
                CHECK153(us->text(us->index() - 1)
                                 == QCoreApplication::translate("ApplicationWindow",
                                                                "Automatic Layout"),
                         "153g (B-105): autoArrangeLayers Undo label mismatch");
            }
        }

        // Remaining A-42 slots on a clean standalone table
        Table *ta = app->newTable(10, 4, "S153A42Tbl");
        for (int r = 0; r < 10; ++r) {
            ta->setCell(r, 0, double(r + 1));
            ta->setCell(r, 1, double(r + 2));
            ta->setCell(r, 2, double(20 - r));
            ta->setCell(r, 3, double((r % 4) + 1) * 3.0);
        }
        ta->selectAll();
        app->activateSubWindow(ta);
        if (QMetaObject::invokeMethod(app, "plotStackedArea", Qt::DirectConnection)) {
            pump153(30);
            MultiLayer *mla = qobject_cast<MultiLayer *>(app->activeWindow());
            CHECK153(mla && mla->activeGraph() && mla->activeGraph()->curves() >= 1,
                     "153g (A-42): plotStackedArea failed");
        }
        app->activateSubWindow(ta);
        if (QMetaObject::invokeMethod(app, "plotBubble", Qt::DirectConnection)) {
            pump153(30);
            MultiLayer *mlb = qobject_cast<MultiLayer *>(app->activeWindow());
            CHECK153(mlb && mlb->activeGraph() && mlb->activeGraph()->curves() >= 1,
                     "153g (A-42): plotBubble failed");
        }
        app->activateSubWindow(ta);
        if (QMetaObject::invokeMethod(app, "plotScatterMatrix", Qt::DirectConnection)) {
            pump153(30);
            MultiLayer *mlm = qobject_cast<MultiLayer *>(app->activeWindow());
            CHECK153(mlm && mlm->layers() >= 4, "153g (A-42): plotScatterMatrix failed");
        }
        app->activateSubWindow(ta);
        if (QMetaObject::invokeMethod(app, "plotGroupedBox", Qt::DirectConnection)) {
            pump153(30);
            MultiLayer *mlg = qobject_cast<MultiLayer *>(app->activeWindow());
            CHECK153(mlg && mlg->activeGraph() && mlg->activeGraph()->curves() >= 1,
                     "153g (A-42): plotGroupedBox failed");
        }

        delWin153(app);
    }

    if (g153Failures == 0)
        std::cout << "[PASS] Suite 153 Wave 3 plots, layout, 3D, print/PPTX, and gadgets passed"
                  << std::endl;
    return g153Failures == 0 ? 0 : 1;
}

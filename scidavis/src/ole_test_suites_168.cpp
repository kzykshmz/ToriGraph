/***************************************************************************
    File                 : ole_test_suites_168.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 168 (G1-01..G1-05):
                           168a  embedded (clipboard) image marker survives copy / paste
                                 and project save / reload;
                           168b  stacked-bar error bars follow the live stack after another
                                 series is edited, hidden, moved to another axis or removed;
                           168c  stacked-bar data labels show the bar's own value;
                           168d  graph duplication keeps curve-label settings on the same
                                 curve although error bars are rebuilt last;
                           168e  style presets leave a hand-placed legend, a user's framed
                                 note and a user-fixed Y range alone, while the program's own
                                 fit callout is still marked and placed clear of the data.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ImageMarker.h"
#include "PolynomialFit.h"
#include "QwtBarCurve.h"
#include "QwtErrorPlotCurve.h"

#include <QFile>
#include <QImage>
#include <QPixmap>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>
#include <memory>

namespace {

int g168Failures = 0;

#define CHECK168(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 168" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g168Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppGuard168
{
    ApplicationWindow *win = nullptr;
    QVariant prevNi;
    bool prevQuitOnLast = true;

    AppGuard168()
        : prevNi(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        win = new ApplicationWindow();
        win->setHeadlessMode(true);
        win->applyUserSettings();
        win->confirmCloseTable = false;
        win->confirmCloseMatrix = false;
        win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = false;
        win->confirmCloseFolder = false;
        win->confirmCloseNotes = false;
    }
    ~AppGuard168()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        qApp->setProperty("torigraph_noninteractive", prevNi);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

void pump168(int rounds = 6)
{
    for (int i = 0; i < rounds; ++i) {
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

std::unique_ptr<ApplicationWindow> saveAndReload168(ApplicationWindow *writer, const QString &tag)
{
    const QByteArray bytes = writer->saveProjectToByteArray();
    const QString tmpPath = QDir::tempPath()
            + QStringLiteral("/torigraph_suite168_%1_%2.sciprj")
                      .arg(tag)
                      .arg(QCoreApplication::applicationPid());
    QFile f(tmpPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(bytes);
        f.close();
    }
    auto *r = new ApplicationWindow();
    r->setHeadlessMode(true);
    r->applyUserSettings();
    r->confirmCloseTable = false;
    r->confirmCloseMatrix = false;
    r->confirmClosePlot2D = false;
    r->confirmClosePlot3D = false;
    r->confirmCloseFolder = false;
    r->confirmCloseNotes = false;
    const bool ok = r->loadProject(tmpPath);
    CHECK168(ok, ": reload of the saved project failed (" << tag.toStdString() << ")");
    QFile::remove(tmpPath);
    return std::unique_ptr<ApplicationWindow>(r);
}

void closeReader168(std::unique_ptr<ApplicationWindow> &r)
{
    if (r) {
        r->savedProject();
        r->setOleEmbeddedMode(true);
        r.reset();
        pump168(4);
    }
}

bool near168(double a, double b, double tol = 1e-6)
{
    return std::isfinite(a) && std::isfinite(b) && std::fabs(a - b) <= tol;
}

int curveIndexByTitle168(Graph *g, const QString &title)
{
    for (int i = 0; i < g->curves(); ++i) {
        QwtPlotCurve *c = g->curve(i);
        if (c && c->title().text() == title && g->curveType(i) != Graph::ErrorBars)
            return i;
    }
    return -1;
}

QStringList svgTexts168(const QString &path)
{
    QStringList out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return out;
    const QString svg = QString::fromUtf8(f.readAll());
    static const QRegularExpression rx(QStringLiteral("<text[^>]*>([^<]*)</text>"));
    auto it = rx.globalMatch(svg);
    while (it.hasNext())
        out << it.next().captured(1).trimmed();
    return out;
}

} // namespace

int runSuite168StackedBarsMarkersPresets(ApplicationWindow * /*mw*/)
{
    g168Failures = 0;
    std::cout << "[INFO] Running Suite 168: embedded image paste, stacked error bars / labels, "
                 "graph copy labels, preset placement...\n";

    // -------------------------------------------------------------------------
    // 168a (G1-01): an embedded image (no file name) keeps its pixels through copy / paste
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_A", 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(2 * r + 1));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_A_2" }, Graph::LineSymbols);
        CHECK168(ml && ml->activeGraph(), "a: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(600, 450);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            QImage img(40, 30, QImage::Format_ARGB32);
            img.fill(QColor(200, 30, 30));
            ImageMarker *src = g->addImage(img);
            CHECK168(src && !src->pixmap().isNull() && src->fileName().isEmpty(),
                     "a: clipboard-style image marker was not embedded");
            const QVector<int> imgKeys = g->imageMarkerKeys();
            CHECK168(imgKeys.size() == 1, "a: expected one image marker after addImage");
            if (src && imgKeys.size() == 1) {
                g->setSelectedMarker(imgKeys[0]);
                const QVector<Graph::MarkerCopySpec> specs = g->captureSelectedMarkers();
                CHECK168(specs.size() == 1, "a: captureSelectedMarkers did not capture the image");
                const QList<long> pasted = g->pasteCopiedMarkers(specs);
                CHECK168(pasted.size() == 1, "a: pasteCopiedMarkers did not paste one marker");
                if (pasted.size() == 1) {
                    ImageMarker *dst = g->imageMarker(pasted[0]);
                    CHECK168(dst && !dst->pixmap().isNull(),
                             "a: pasted embedded image has a null pixmap (drawn empty)");
                    CHECK168(dst && dst->pixmap().size() == QSize(40, 30)
                                     && dst->pixmap().toImage().pixelColor(5, 5)
                                             == QColor(200, 30, 30),
                             "a: pasted embedded image lost its pixels");
                }

                // Older single-marker path: copyMarker() / pasteMarker()
                g->setSelectedMarker(imgKeys[0]);
                g->copyMarker();
                g->setCopiedMarkerType(Graph::Image);
                g->pasteMarker();
                const QVector<int> afterLegacy = g->imageMarkerKeys();
                CHECK168(afterLegacy.size() == 3, "a: pasteMarker did not add an image marker");
                if (afterLegacy.size() == 3) {
                    ImageMarker *legacy = g->imageMarker(afterLegacy.last());
                    CHECK168(legacy && !legacy->pixmap().isNull(),
                             "a: pasteMarker made an empty copy of the embedded image");
                }

                // Save / reload: every copy is written with its Base64 pixels
                std::unique_ptr<ApplicationWindow> rd = saveAndReload168(w, QStringLiteral("img"));
                MultiLayer *mlR =
                        rd ? qobject_cast<MultiLayer *>(rd->window(ml->objectName())) : nullptr;
                CHECK168(mlR && mlR->activeGraph(), "a: reloaded graph missing");
                if (mlR && mlR->activeGraph()) {
                    Graph *gR = mlR->activeGraph();
                    int nonNull = 0;
                    for (int k : gR->imageMarkerKeys()) {
                        ImageMarker *im = gR->imageMarker(k);
                        if (im && !im->pixmap().isNull())
                            ++nonNull;
                    }
                    CHECK168(gR->imageMarkerKeys().size() == 3 && nonNull == 3,
                             "a: pasted embedded images lost on reload (images="
                                     << gR->imageMarkerKeys().size() << ", with pixels=" << nonNull
                                     << ")");
                }
                closeReader168(rd);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168b (G1-02): error bars on a stacked bar sit on the live top of the stack
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_B", 3, 4);
        t->setColName(0, "X");
        t->setColName(1, "A");
        t->setColName(2, "B");
        t->setColName(3, "BErr");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        t->setColPlotDesignation(3, SciDAVis::yErr);
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 2.0);
            t->setCell(r, 2, 3.0);
            t->setCell(r, 3, 1.0);
        }
        MultiLayer *ml =
                w->multilayerPlot(t, QStringList { "T168_B_A", "T168_B_B" }, Graph::VerticalBars);
        CHECK168(ml && ml->activeGraph(), "b: failed to create bar plot");
        if (ml && ml->activeGraph()) {
            ml->resize(600, 450);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            auto *bcA = dynamic_cast<QwtBarCurve *>(g->curve(0));
            auto *bcB = dynamic_cast<QwtBarCurve *>(g->curve(1));
            CHECK168(bcA && bcB, "b: bar curves missing");
            if (bcA && bcB) {
                bcA->setStackMode(QwtBarCurve::StackCumulative);
                bcB->setStackMode(QwtBarCurve::StackCumulative);
                const bool added = g->addErrorBars("T168_B_X", "T168_B_B", t, "T168_B_BErr");
                auto *er = added ? dynamic_cast<QwtErrorPlotCurve *>(g->curve(g->curves() - 1))
                                 : nullptr;
                CHECK168(er, "b: addErrorBars failed");
                if (er) {
                    g->replot();
                    CHECK168(near168(er->y(0), 5.0) && near168(er->errorValue(0), 1.0),
                             "b: initial stacked error bar not at top 2+3=5 (y=" << er->y(0)
                                                                                 << ")");

                    // Edit the lower series' value
                    t->setCell(0, 1, 7.0);
                    g->updateCurvesData(t, "T168_B_A");
                    g->replot();
                    CHECK168(near168(er->y(0), 10.0),
                             "b: after editing the lower series the error bar stayed at y="
                                     << er->y(0) << " (expected new top 7+3=10)");

                    // Hide the lower series: B stands alone
                    g->showCurve(0, false);
                    g->replot();
                    CHECK168(near168(er->y(0), 3.0),
                             "b: after hiding the lower series the error bar stayed at y="
                                     << er->y(0) << " (expected 3)");
                    g->showCurve(0, true);
                    g->replot();
                    CHECK168(near168(er->y(0), 10.0),
                             "b: after showing the lower series again y=" << er->y(0));

                    // Move the lower series to the right Y axis: it leaves B's stack
                    g->enableAxis(QwtPlot::yRight, true);
                    g->setCurveAxes(0, QwtPlot::xBottom, QwtPlot::yRight);
                    g->replot();
                    CHECK168(near168(er->y(0), 3.0),
                             "b: after moving the lower series to another axis y="
                                     << er->y(0) << " (expected 3)");
                    g->setCurveAxes(0, QwtPlot::xBottom, QwtPlot::yLeft);
                    g->replot();
                    CHECK168(near168(er->y(0), 10.0),
                             "b: after moving the lower series back y=" << er->y(0));

                    // 100 % stack: the error length follows the category total
                    bcA->setStackMode(QwtBarCurve::StackPercent100);
                    bcB->setStackMode(QwtBarCurve::StackPercent100);
                    g->replot();
                    CHECK168(near168(er->y(0), 100.0) && near168(er->errorValue(0), 10.0),
                             "b: 100% stack error bar y=" << er->y(0)
                                                          << " err=" << er->errorValue(0)
                                                          << " (expected 100 +/- 10)");
                    t->setCell(0, 1, 2.0); // total 5 -> 1 * 100 / 5 = 20
                    g->updateCurvesData(t, "T168_B_A");
                    g->replot();
                    CHECK168(near168(er->y(0), 100.0) && near168(er->errorValue(0), 20.0),
                             "b: 100% stack after edit y=" << er->y(0)
                                                           << " err=" << er->errorValue(0)
                                                           << " (expected 100 +/- 20)");

                    // Remove the lower series: B alone -> 1 * 100 / 3
                    g->removeCurve(0);
                    g->replot();
                    CHECK168(near168(er->y(0), 100.0)
                                     && near168(er->errorValue(0), 100.0 / 3.0, 1e-6),
                             "b: 100% stack after removing the lower series err="
                                     << er->errorValue(0) << " (expected 33.333)");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168c (G1-03): data labels on stacked bars show the bar's own value
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_C", 2, 3);
        t->setColName(0, "X");
        t->setColName(1, "A");
        t->setColName(2, "B");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        for (int r = 0; r < 2; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 3.7); // 100 %: 37 % and the top at 100 %
            t->setCell(r, 2, 6.3);
        }
        MultiLayer *ml =
                w->multilayerPlot(t, QStringList { "T168_C_A", "T168_C_B" }, Graph::VerticalBars);
        CHECK168(ml && ml->activeGraph(), "c: failed to create bar plot");
        QTemporaryDir tmp;
        if (ml && ml->activeGraph() && tmp.isValid()) {
            ml->resize(640, 480);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            for (int i = 0; i < 2; ++i) {
                if (auto *bc = dynamic_cast<QwtBarCurve *>(g->curve(i)))
                    bc->setStackMode(QwtBarCurve::StackPercent100);
                Graph::CurveLabelSpec spec;
                spec.enabled = true;
                spec.format = 0;
                spec.position = Graph::CurveLabelSpec::PosCenter;
                g->setCurveLabelSpec(i, spec);
            }
            g->replot();
            const QString svgPath = tmp.filePath(QStringLiteral("stack_labels.svg"));
            QString err;
            CHECK168(g->exportSVGChecked(svgPath, &err),
                     "c: SVG export failed: " << err.toStdString());
            const QStringList texts = svgTexts168(svgPath);
            CHECK168(texts.contains(QStringLiteral("3.7")) && texts.contains(QStringLiteral("6.3")),
                     "c: stacked bar labels do not show the bars' own values; texts="
                             << texts.join(QStringLiteral("|")).toStdString());
            CHECK168(!texts.contains(QStringLiteral("37")),
                     "c: a stacked bar label shows its cumulative 100% position (37)");
            CHECK168(texts.count(QStringLiteral("100")) <= 1,
                     "c: the top stacked bar label shows the stack total 100");
        }
    }

    // -------------------------------------------------------------------------
    // 168d (G1-04): graph duplication keeps curve-label settings on the same curve
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_D", 5, 4);
        t->setColName(0, "X");
        t->setColName(1, "A");
        t->setColName(2, "AErr");
        t->setColName(3, "B");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::yErr);
        t->setColPlotDesignation(3, SciDAVis::Y);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(r + 2));
            t->setCell(r, 2, 0.3);
            t->setCell(r, 3, double(10 - r));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_D_A" }, Graph::LineSymbols);
        CHECK168(ml && ml->activeGraph(), "d: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(600, 450);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            // Source order [A, errA, B]
            CHECK168(g->addErrorBars("T168_D_X", "T168_D_A", t, "T168_D_AErr"),
                     "d: addErrorBars failed");
            CHECK168(g->insertCurve(t, "T168_D_B", Graph::LineSymbols), "d: insertCurve B failed");
            const int idxB = curveIndexByTitle168(g, "T168_D_B");
            CHECK168(g->curves() == 3 && idxB == 2 && g->curveType(1) == Graph::ErrorBars,
                     "d: source curve order is not [A, errA, B]");
            if (idxB == 2) {
                Graph::CurveLabelSpec spec;
                spec.enabled = true;
                spec.format = 2;
                spec.fontSize = 13;
                g->setCurveLabelSpec(idxB, spec);

                MultiLayer *dup = qobject_cast<MultiLayer *>(w->clone(ml));
                CHECK168(dup && dup->activeGraph(), "d: duplicating the graph failed");
                if (dup && dup->activeGraph()) {
                    Graph *gd = dup->activeGraph();
                    const int dB = curveIndexByTitle168(gd, "T168_D_B");
                    const int dA = curveIndexByTitle168(gd, "T168_D_A");
                    CHECK168(dB >= 0 && gd->hasCurveLabelSpec(dB) && gd->curveLabelSpec(dB).enabled
                                     && gd->curveLabelSpec(dB).fontSize == 13,
                             "d: the copy lost the label settings of curve B");
                    int labelled = 0;
                    for (int i = 0; i < gd->curves(); ++i) {
                        if (gd->hasCurveLabelSpec(i) && gd->curveLabelSpec(i).enabled) {
                            ++labelled;
                            CHECK168(i == dB,
                                     "d: the copy put B's label settings on curve "
                                             << i << " (type " << gd->curveType(i) << ")");
                        }
                    }
                    CHECK168(labelled == 1 && dA >= 0 && !gd->hasCurveLabelSpec(dA),
                             "d: label settings in the copy are not only on B (count=" << labelled
                                                                                       << ")");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168e (G1-05): presets leave the user's legend / framed note / fixed Y range alone
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_E", 11, 2);
        for (int r = 0; r < 11; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_E_2" }, Graph::LineSymbols);
        CHECK168(ml && ml->activeGraph(), "e: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(620, 480);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            Plot *pl = g->plotWidget();
            // A grid of points over the whole canvas: no box can avoid the data, so the old code
            // widened the Y range to make room.
            Table *grid = w->newTable("T168_G", 21 * 21, 2);
            for (int r = 0; r < 21 * 21; ++r) {
                grid->setCell(r, 0, 0.5 * double(r % 21));
                grid->setCell(r, 1, 0.5 * double(r / 21));
            }
            CHECK168(g->insertCurve(grid, "T168_G_2", Graph::Scatter), "e: grid curve failed");
            g->setScale(QwtPlot::xBottom, 0.0, 10.0);
            g->setScale(QwtPlot::yLeft, 0.0, 10.0);
            g->setAxisRangeUserFixed(QwtPlot::yLeft, true); // as the axis dialog does
            CHECK168(g->isAxisRangeUserFixed(QwtPlot::yLeft)
                             && !g->isAxisRangeUserFixed(QwtPlot::xBottom),
                     "e: only the Y range chosen by the user may count as user-fixed");
            g->replot();
            pump168(2);

            const QwtScaleMap xMap = pl->canvasMap(QwtPlot::xBottom);
            const QwtScaleMap yMap = pl->canvasMap(QwtPlot::yLeft);
            // Legend dragged by hand onto the middle of the data line (anchor cleared as a drag
            // does)
            Legend *leg = g->legend();
            CHECK168(leg != nullptr, "e: graph has no legend");
            // User's framed note on the data line too
            Legend *note = g->newLegend(QStringLiteral("aged 2 h"));
            CHECK168(note != nullptr, "e: newLegend failed");
            if (leg && note) {
                leg->setOrigin(QPoint(xMap.transform(5.6), yMap.transform(7.2)));
                pl->setProperty("_toriLegendAnchor", QVariant());
                note->setFrameStyle(Legend::Line);
                QFont nf = note->font();
                nf.setBold(true);
                nf.setPointSizeF(10.0); // small enough to stay inside the smaller preset canvas
                note->setFont(nf);
                note->setOrigin(QPoint(xMap.transform(1.0), yMap.transform(2.6)));
                CHECK168(!note->isAutoCallout(), "e: a user note must not be an auto callout");
                g->replot();

                const double legX = leg->xValue(), legY = leg->yValue();
                const double noteX = note->xValue(), noteY = note->yValue();
                const QwtScaleDiv *ysd0 = pl->axisScaleDiv(QwtPlot::yLeft);
                const double yLo0 = ysd0->lowerBound(), yHi0 = ysd0->upperBound();

                ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                pump168(4);

                const QwtScaleDiv *ysd1 = pl->axisScaleDiv(QwtPlot::yLeft);
                CHECK168(near168(ysd1->lowerBound(), yLo0, 1e-9)
                                 && near168(ysd1->upperBound(), yHi0, 1e-9),
                         "e: preset widened the user-fixed Y range ["
                                 << yLo0 << ", " << yHi0 << "] -> [" << ysd1->lowerBound() << ", "
                                 << ysd1->upperBound() << "]");
                CHECK168(near168(note->xValue(), noteX, 1e-6)
                                 && near168(note->yValue(), noteY, 1e-6),
                         "e: preset moved the user's framed note ("
                                 << noteX << ", " << noteY << ") -> (" << note->xValue() << ", "
                                 << note->yValue() << ")");
                CHECK168(g->legend() == leg && near168(leg->xValue(), legX, 1e-6)
                                 && near168(leg->yValue(), legY, 1e-6),
                         "e: preset moved the hand-placed legend ("
                                 << legX << ", " << legY << ") -> (" << leg->xValue() << ", "
                                 << leg->yValue() << ")");

                std::unique_ptr<ApplicationWindow> rd =
                        saveAndReload168(w, QStringLiteral("range"));
                MultiLayer *mlR =
                        rd ? qobject_cast<MultiLayer *>(rd->window(ml->objectName())) : nullptr;
                CHECK168(mlR && mlR->activeGraph()
                                 && mlR->activeGraph()->isAxisRangeUserFixed(QwtPlot::yLeft)
                                 && !mlR->activeGraph()->isAxisRangeUserFixed(QwtPlot::xBottom),
                         "e: the user-fixed Y range mark was not kept across save / reload");
                closeReader168(rd);
            }
        }
    }

    // 168e-2: the program's own fit callout is still marked and kept clear of the data
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_F", 10, 2);
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 2.0 * double(r + 1) + 1.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_F_2" }, Graph::Scatter);
        CHECK168(ml && ml->activeGraph(), "e2: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(620, 460);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            LinearFit fit(w, g, g->curve(0)->title().text());
            fit.fit();
            Legend *callout = fit.insertFitSummaryBoxOnGraph();
            CHECK168(callout && callout->isAutoCallout(),
                     "e2: the fit summary callout is not marked as an auto callout");
            if (callout) {
                ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                pump168(4);
                const QRect padBox = callout->rect().adjusted(-3, -3, 3, 3);
                const QwtPlotCurve *cv = g->curve(0);
                const QwtScaleMap xMap = g->plotWidget()->canvasMap(cv->xAxis());
                const QwtScaleMap yMap = g->plotWidget()->canvasMap(cv->yAxis());
                int hits = 0;
                for (int pi = 0; pi < cv->dataSize(); ++pi) {
                    if (padBox.contains(
                                QPoint(xMap.transform(cv->x(pi)), yMap.transform(cv->y(pi)))))
                        ++hits;
                }
                CHECK168(hits == 0,
                         "e2: after the preset the fit callout overlaps " << hits
                                                                          << " data points");
                CHECK168(callout->isAutoCallout(), "e2: the preset cleared the auto-callout mark");
            }
        }
    }

    if (g168Failures > 0) {
        std::cerr << "[FAIL] Suite 168 completed with " << g168Failures << " failure(s).\n";
        return 1;
    }
    std::cout << "[PASS] Suite 168 passed.\n";
    return 0;
}

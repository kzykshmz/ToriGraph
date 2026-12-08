#include "ole_test_common.h"

#include <QElapsedTimer>
#include <QImage>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QUndoStack>

#include <algorithm>
#include <iostream>

// =============================================================================
// Suite 148: default tick lengths (major 6 px / minor 3 px) and tick / frame line widths
//   148a a new graph gets major 6 / minor 3 px ticks; the tick line width follows the frame
//   148b the tick line width is independent of the frame (axes) line width; 0 follows it again
//   148c inward ticks on screen are drawn with the tick width, the frame with the frame width
//   148d outward ticks (axis widget) are drawn with the tick width
//   148e the tick line width survives save -> reopen; a graph without one does not gain one
//   148f settings: the old 9 / 5 px defaults are migrated once to 6 / 3; the default tick line
//        width is read from /2DPlots/Ticks/LineWidth and given to new graphs
//   148g the Graph Inspector's tick / frame line width boxes apply with one Undo step each
// =============================================================================

namespace {

int g148Failures = 0;

#define CHECK148(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 148: " << msg << " (line " << __LINE__ << ")" << std::endl;       \
            ++g148Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard148
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard148()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard148()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump148(int ms = 120)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

ApplicationWindow *newWindow148()
{
    auto *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmCloseTable = false;
    w->confirmClosePlot2D = false;
    w->confirmCloseFolder = false;
    return w;
}

void deleteWindow148(ApplicationWindow *w)
{
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

MultiLayer *makeGraph148(ApplicationWindow *w, const QString &tableName)
{
    Table *t = w->newTable(tableName, 5, 2);
    if (!t)
        return nullptr;
    for (int r = 0; r < 5; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r * r));
    }
    return w->multilayerPlot(t, QStringList() << (tableName + QStringLiteral("_2")),
                             Graph::LineSymbols);
}

bool dark148(QRgb c)
{
    return qGray(c) < 200;
}

//! Height (rows) of the thickest horizontal tick met along column \a x between rows
//! [y0, y1): a run of consecutive rows whose pixel at x is dark.
int thickestRunAlongColumn148(const QImage &img, int x, int y0, int y1)
{
    int best = 0, cur = 0;
    for (int y = y0; y < y1; ++y) {
        if (dark148(img.pixel(x, y))) {
            ++cur;
            best = std::max(best, cur);
        } else {
            cur = 0;
        }
    }
    return best;
}

//! Number of dark pixels from the left edge of row \a y.
int leftRun148(const QImage &img, int y)
{
    int n = 0;
    while (n < img.width() && dark148(img.pixel(n, y)))
        ++n;
    return n;
}

struct CanvasProbe148
{
    int frame = -1; //!< thinnest left dark run = the frame (axis backbone) width
    int tick = -1; //!< thickest major tick along the left edge
};

//! Measures the left frame and the inward yLeft major ticks in a grab of the canvas.
CanvasProbe148 probeCanvas148(Graph *g)
{
    CanvasProbe148 p;
    Plot *plot = g->plotWidget();
    plot->replot();
    pump148(60);
    // The canvas itself is transparent (a grab of it alone comes out black): grab the plot and
    // cut the canvas out of it.
    // The canvas and the plot are transparent (a grab of them comes out black): render the plot
    // onto white and cut the canvas out of it.
    QImage full(plot->size(), QImage::Format_RGB32);
    full.fill(Qt::white);
    plot->render(&full, QPoint(), QRegion(), QWidget::DrawChildren);
    const QImage img = full.copy(plot->canvas()->geometry());
    if (img.isNull() || img.width() < 40 || img.height() < 40)
        return p;
    // Rows away from the corners (the top-axis ticks and the data near the origin).
    const int y0 = img.height() * 15 / 100, y1 = img.height() * 70 / 100;
    int minRun = img.width();
    for (int y = y0; y < y1; ++y)
        minRun = std::min(minRun, leftRun148(img, y));
    p.frame = minRun;
    // A column inside the major ticks but outside the minor ones and the frame.
    const int x = minRun + 1;
    if (x < img.width())
        p.tick = thickestRunAlongColumn148(img, x, y0, y1);
    return p;
}

//! Thickest outward yLeft tick in a grab of the left axis widget, along a column just inside
//! the widget's canvas side (the tick labels are further out).
int probeOutwardTick148(Graph *g)
{
    Plot *plot = g->plotWidget();
    plot->replot();
    pump148(60);
    QwtScaleWidget *sw = plot->axisWidget(QwtPlot::yLeft);
    if (!sw)
        return -1;
    const QImage img = sw->grab().toImage().convertToFormat(QImage::Format_RGB32);
    if (img.isNull() || img.width() < 10 || img.height() < 40)
        return -1;
    const int x = img.width() - 3;
    return thickestRunAlongColumn148(img, x, img.height() * 15 / 100, img.height() * 70 / 100);
}

void setAllTicks148(Graph *g, int type)
{
    QList<int> l;
    l << type << type << type << type;
    g->setMajorTicksType(l);
    g->setMinorTicksType(l);
}

} // namespace

int runSuite148TickAndFrameLineWidth(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 148: default tick lengths, tick / frame line widths...\n";
    g148Failures = 0;
    NonInteractiveGuard148 guard;

    QSettings &st = ApplicationWindow::getSettings();

    // ---- 148f (first half): fresh / old settings are migrated to 6 / 3 ----------------------
    st.setValue("/2DPlots/ToriGraphStyleVersion", 6);
    st.setValue("/2DPlots/Ticks/MajTicksLength", 9);
    st.setValue("/2DPlots/Ticks/MinTicksLength", 5);
    st.remove("/2DPlots/Ticks/LineWidth");
    st.sync();

    QTemporaryDir tmp;
    CHECK148(tmp.isValid(), "temp dir creation failed");
    const QString prj = tmp.filePath(QStringLiteral("tickwidth_148.sciprj"));

    ApplicationWindow *w = newWindow148();
    CHECK148(w->majTicksLength == 6 && w->minTicksLength == 3,
             "148f: old 9/5 settings not migrated: " << w->majTicksLength << "/"
                                                     << w->minTicksLength);
    CHECK148(w->ticksLineWidth == 0, "148f: default tick line width " << w->ticksLineWidth);

    MultiLayer *mlA = makeGraph148(w, QStringLiteral("TickWidthA148"));
    MultiLayer *mlB = makeGraph148(w, QStringLiteral("TickWidthB148"));
    CHECK148(mlA && mlA->activeGraph() && mlB && mlB->activeGraph(), "graphs not created");
    if (mlA && mlA->activeGraph() && mlB && mlB->activeGraph()) {
        mlA->show();
        mlA->resize(520, 480);
        pump148();
        Graph *g = mlA->activeGraph();
        Plot *plot = g->plotWidget();

        // ---- 148a ------------------------------------------------------------------------
        CHECK148(g->majorTickLength() == 6 && g->minorTickLength() == 3,
                 "148a: new graph ticks " << g->majorTickLength() << "/" << g->minorTickLength());
        CHECK148(!g->hasOwnTicksLinewidth() && g->ticksLinewidth() == plot->axesLinewidth(),
                 "148a: tick width " << g->ticksLinewidth() << " does not follow the frame "
                                     << plot->axesLinewidth());

        // ---- 148b ------------------------------------------------------------------------
        g->setAxesLinewidth(4);
        CHECK148(g->ticksLinewidth() == 4, "148b: tick width did not follow the frame (4)");
        g->setTicksLinewidth(1);
        CHECK148(g->hasOwnTicksLinewidth() && g->ticksLinewidth() == 1
                         && plot->axesLinewidth() == 4,
                 "148b: own tick width not set: " << g->ticksLinewidth() << " frame "
                                                  << plot->axesLinewidth());
        g->setAxesLinewidth(5);
        CHECK148(g->ticksLinewidth() == 1, "148b: frame change moved the own tick width to "
                                                   << g->ticksLinewidth());
        g->setTicksLinewidth(0);
        CHECK148(!g->hasOwnTicksLinewidth() && g->ticksLinewidth() == 5,
                 "148b: 0 did not make the ticks follow the frame: " << g->ticksLinewidth());

        // ---- 148c: inward ticks on screen ------------------------------------------------
        setAllTicks148(g, ScaleDraw::In);
        g->changeTicksLength(3, 10);
        g->setAxesLinewidth(2);
        g->setTicksLinewidth(1);
        const CanvasProbe148 thin = probeCanvas148(g);
        g->setTicksLinewidth(6);
        const CanvasProbe148 thick = probeCanvas148(g);
        g->setTicksLinewidth(0);
        const CanvasProbe148 follow = probeCanvas148(g);
        CHECK148(thin.frame > 0 && thin.tick > 0, "148c: could not measure the canvas ("
                                                          << thin.frame << ", " << thin.tick << ")");
        CHECK148(thin.frame == thick.frame,
                 "148c: the tick width changed the frame: " << thin.frame << " vs " << thick.frame);
        CHECK148(thick.tick >= thin.tick + 3,
                 "148c: inward ticks not thicker: 1 px -> " << thin.tick << " rows, 6 px -> "
                                                            << thick.tick << " rows");
        // (a 1 px line between pixel rows is antialiased over 2 rows, as wide as the 2 px frame)
        CHECK148(follow.tick >= thin.tick && follow.tick < thick.tick,
                 "148c: following the 2 px frame gave " << follow.tick << " rows (1 px: "
                                                        << thin.tick << ", 6 px: " << thick.tick
                                                        << ")");

        // ---- 148d: outward ticks ---------------------------------------------------------
        setAllTicks148(g, ScaleDraw::Out);
        g->setTicksLinewidth(1);
        const int outThin = probeOutwardTick148(g);
        g->setTicksLinewidth(6);
        const int outThick = probeOutwardTick148(g);
        CHECK148(outThin > 0, "148d: no outward tick found (" << outThin << ")");
        CHECK148(outThick >= outThin + 3,
                 "148d: outward ticks not thicker: 1 px -> " << outThin << " rows, 6 px -> "
                                                             << outThick << " rows");

        // leave A with an own width (and B without) for the round trip
        setAllTicks148(g, ScaleDraw::In);
        g->setAxesLinewidth(3);
        g->setTicksLinewidth(1);

        // ---- 148g: Graph Inspector -------------------------------------------------------
        GraphInspectorDock *dock = w->graphInspectorDock();
        CHECK148(dock != nullptr, "148g: graph inspector dock missing");
        if (dock) {
            Graph *gb = mlB->activeGraph();
            w->activateSubWindow(mlB);
            mlB->show();
            dock->setTargetMultiLayer(mlB, true);
            pump148();
            auto *tickSpin = dock->findChild<QSpinBox *>(QStringLiteral("InspectorTickLineWidthSpin"));
            auto *frameSpin =
                    dock->findChild<QSpinBox *>(QStringLiteral("InspectorFrameLineWidthSpin"));
            CHECK148(tickSpin && frameSpin, "148g: inspector line width boxes missing");
            QUndoStack *us = mlB->undoStack();
            if (tickSpin && frameSpin) {
                CHECK148(frameSpin->value() == gb->plotWidget()->axesLinewidth()
                                 && tickSpin->value() == 0, // 0 = "Same as frame line"
                         "148g: boxes show " << tickSpin->value() << "/" << frameSpin->value());
                const int idx0 = us ? us->index() : 0;
                tickSpin->setValue(4);
                pump148(400);
                gb = mlB->activeGraph();
                CHECK148(gb && gb->hasOwnTicksLinewidth() && gb->ticksLinewidth() == 4,
                         "148g: tick width box not applied: " << (gb ? gb->ticksLinewidth() : -1));
                if (us)
                    CHECK148(us->index() == idx0 + 1,
                             "148g: tick width change made " << (us->index() - idx0)
                                                             << " undo steps");
                frameSpin->setValue(3);
                pump148(400);
                gb = mlB->activeGraph();
                CHECK148(gb && gb->plotWidget()->axesLinewidth() == 3 && gb->ticksLinewidth() == 4,
                         "148g: frame box: frame " << (gb ? gb->plotWidget()->axesLinewidth() : -1)
                                                   << " ticks "
                                                   << (gb ? gb->ticksLinewidth() : -1));
                if (us) {
                    us->undo();
                    pump148();
                    us->undo();
                    pump148();
                    gb = mlB->activeGraph();
                    CHECK148(gb && !gb->hasOwnTicksLinewidth()
                                     && gb->plotWidget()->axesLinewidth() != 3,
                             "148g: two Undo steps did not restore the widths: ticks "
                                     << (gb ? gb->ticksLinewidth() : -1) << " own "
                                     << (gb ? gb->hasOwnTicksLinewidth() : true));
                    CHECK148(gb && tickSpin->value() == 0
                                     && frameSpin->value() == gb->plotWidget()->axesLinewidth(),
                             "148g: inspector not refreshed after Undo");
                }
            }
        }

        CHECK148(w->saveFolder(w->projectFolder(), prj), "148e: saving the project failed");
    }
    deleteWindow148(w);

    // ---- 148e: save -> reopen ------------------------------------------------------------
    {
        ApplicationWindow *rd = newWindow148();
        rd->setHeadlessMode(true);
        CHECK148(rd->loadProject(prj), "148e: reopening the project failed");
        QCoreApplication::processEvents();
        Graph *ra = nullptr, *rb = nullptr;
        for (MyWidget *wd : rd->windowsList()) {
            if (MultiLayer *m = qobject_cast<MultiLayer *>(wd)) {
                if (!m->activeGraph())
                    continue;
                if (m->activeGraph()->hasOwnTicksLinewidth())
                    ra = m->activeGraph();
                else
                    rb = m->activeGraph();
            }
        }
        CHECK148(ra && ra->ticksLinewidth() == 1 && ra->plotWidget()->axesLinewidth() == 3,
                 "148e: graph A reopened with tick width "
                         << (ra ? ra->ticksLinewidth() : -1) << " frame "
                         << (ra ? ra->plotWidget()->axesLinewidth() : -1));
        CHECK148(rb && !rb->hasOwnTicksLinewidth()
                         && rb->ticksLinewidth() == rb->plotWidget()->axesLinewidth(),
                 "148e: graph B gained a tick width on reopening");
        deleteWindow148(rd);
    }

    // ---- 148f (second half): values saved after the migration are kept ------------------
    st.setValue("/2DPlots/ToriGraphStyleVersion", 7);
    st.setValue("/2DPlots/Ticks/MajTicksLength", 9);
    st.setValue("/2DPlots/Ticks/MinTicksLength", 5);
    st.setValue("/2DPlots/Ticks/LineWidth", 1);
    st.sync();
    {
        ApplicationWindow *w2 = newWindow148();
        CHECK148(w2->majTicksLength == 9 && w2->minTicksLength == 5,
                 "148f: lengths chosen after the migration were reset: " << w2->majTicksLength
                                                                         << "/"
                                                                         << w2->minTicksLength);
        CHECK148(w2->ticksLineWidth == 1, "148f: /Ticks/LineWidth not read: " << w2->ticksLineWidth);
        MultiLayer *mlC = makeGraph148(w2, QStringLiteral("TickWidthC148"));
        Graph *gc = mlC ? mlC->activeGraph() : nullptr;
        CHECK148(gc && gc->hasOwnTicksLinewidth() && gc->ticksLinewidth() == 1,
                 "148f: new graph did not get the default tick width: "
                         << (gc ? gc->ticksLinewidth() : -1));
        deleteWindow148(w2);
    }

    if (g148Failures == 0)
        std::cout << "[PASS] Suite 148 tick / frame line width passed" << std::endl;
    return g148Failures == 0 ? 0 : 1;
}

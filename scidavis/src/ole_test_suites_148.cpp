#include "ole_test_common.h"
#include "AxesDialog.h"
#include "CurveMathTools.h"
#include "PlotDialog.h"
#include "PlotStyleLimits.h"

#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QListWidget>
#include <QMdiArea>
#include <QMenu>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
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

    // ---- 148f (first half): fresh / old settings are migrated to v8 defaults ----------------
    st.setValue("/2DPlots/ToriGraphStyleVersion", 6);
    st.setValue("/2DPlots/General/AxesLineWidth", 2);
    st.setValue("/2DPlots/Ticks/MajTicksLength", 9);
    st.setValue("/2DPlots/Ticks/MinTicksLength", 5);
    st.remove("/2DPlots/Ticks/LineWidth");
    st.setValue("/2DPlots/Legend/BackgroundColor", QStringLiteral("#ffffffff"));
    st.setValue("/2DPlots/Legend/Transparency", 255);
    st.sync();

    QTemporaryDir tmp;
    CHECK148(tmp.isValid(), "temp dir creation failed");
    const QString prj = tmp.filePath(QStringLiteral("tickwidth_148.sciprj"));

    ApplicationWindow *w = newWindow148();
    CHECK148(w->axesLineWidth == 1,
             "148f: old 2px frame width not migrated to 1: " << w->axesLineWidth);
    CHECK148(w->majTicksLength == 4 && w->minTicksLength == 2,
             "148f: old 9/5 settings not migrated to 4/2: " << w->majTicksLength << "/"
                                                            << w->minTicksLength);
    CHECK148(w->ticksLineWidth == 0, "148f: default tick line width " << w->ticksLineWidth);
    CHECK148(qRound(w->plotAxesFont.pointSizeF()) == 22
                     && qRound(w->plotNumbersFont.pointSizeF()) == 20
                     && qRound(w->plotLegendFont.pointSizeF()) == 18
                     && qRound(w->plotTitleFont.pointSizeF()) == 22,
             "148f: v8 fonts not migrated: " << w->plotAxesFont.pointSizeF() << "/"
                                             << w->plotNumbersFont.pointSizeF() << "/"
                                             << w->plotLegendFont.pointSizeF() << "/"
                                             << w->plotTitleFont.pointSizeF());
    CHECK148(w->legendBackground.alpha() == 0,
             "148f: v8 legendBackground alpha not 0: " << w->legendBackground.alpha());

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
        CHECK148(g->majorTickLength() == 4 && g->minorTickLength() == 2,
                 "148a: new graph ticks " << g->majorTickLength() << "/" << g->minorTickLength());
        CHECK148(plot->axesLinewidth() == 1,
                 "148a: new graph frame width " << plot->axesLinewidth());
        CHECK148(!g->hasOwnTicksLinewidth() && g->ticksLinewidth() == plot->axesLinewidth(),
                 "148a: tick width " << g->ticksLinewidth() << " does not follow the frame "
                                     << plot->axesLinewidth());
        CHECK148(mlA->pageBackgroundColor() == QColor(255, 255, 255, 0),
                 "148a: new graph page background not transparent: alpha="
                         << mlA->pageBackgroundColor().alpha());
        CHECK148(g->legend() && g->legend()->backgroundColor().alpha() == 0,
                 "148a: new graph legend background not transparent");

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

    // ---- 148f (second half): v7 -> v8 migration & v8 user-value preservation -------------
    st.setValue("/2DPlots/ToriGraphStyleVersion", 7);
    st.setValue("/2DPlots/General/AxesLineWidth", 2);
    st.setValue("/2DPlots/General/Fonts",
                QStringList() << "Arial" << "14" << "50" << "0"
                              << "Arial" << "12" << "50" << "0"
                              << "Arial" << "10" << "50" << "0"
                              << "Arial" << "14" << "50" << "0");
    st.setValue("/2DPlots/Ticks/MajTicksLength", 6);
    st.setValue("/2DPlots/Ticks/MinTicksLength", 3);
    st.setValue("/2DPlots/Legend/BackgroundColor", QStringLiteral("#ffffffff"));
    st.setValue("/2DPlots/Legend/Transparency", 255);
    st.setValue("/2DPlots/LastGraphSettings/HasSettings", true);
    st.setValue("/2DPlots/LastGraphSettings/PageBgColor", QStringLiteral("#ffffffff"));
    st.sync();
    {
        ApplicationWindow *wMig = newWindow148();
        CHECK148(wMig->axesLineWidth == 1 && wMig->majTicksLength == 4 && wMig->minTicksLength == 2,
                 "148f: v7->v8 migration failed: lw=" << wMig->axesLineWidth
                                                      << " ticks=" << wMig->majTicksLength << "/"
                                                      << wMig->minTicksLength);
        CHECK148(qRound(wMig->plotAxesFont.pointSizeF()) == 22
                         && qRound(wMig->plotNumbersFont.pointSizeF()) == 20
                         && qRound(wMig->plotLegendFont.pointSizeF()) == 18
                         && qRound(wMig->plotTitleFont.pointSizeF()) == 22,
                 "148f: v7->v8 font migration failed");
        CHECK148(wMig->legendBackground.alpha() == 0,
                 "148f: v7->v8 legend transparency migration failed: "
                         << wMig->legendBackground.alpha());
        MultiLayer *mlMig = makeGraph148(wMig, QStringLiteral("MigV8_148"));
        CHECK148(mlMig && mlMig->pageBackgroundColor() == QColor(255, 255, 255, 0),
                 "148f: v7->v8 pageBg migration failed: alpha="
                         << (mlMig ? mlMig->pageBackgroundColor().alpha() : -1));
        deleteWindow148(wMig);
    }

    st.setValue("/2DPlots/ToriGraphStyleVersion", 8);
    st.setValue("/2DPlots/General/AxesLineWidth", 3);
    st.setValue("/2DPlots/General/Fonts",
                QStringList() << "Arial" << "15" << "50" << "0"
                              << "Arial" << "13" << "50" << "0"
                              << "Arial" << "11" << "50" << "0"
                              << "Arial" << "16" << "50" << "0");
    st.setValue("/2DPlots/Ticks/MajTicksLength", 9);
    st.setValue("/2DPlots/Ticks/MinTicksLength", 5);
    st.setValue("/2DPlots/Ticks/LineWidth", 1);
    st.setValue("/2DPlots/Legend/Transparency", 255);
    st.setValue("/2DPlots/LastGraphSettings/HasSettings", true);
    st.setValue("/2DPlots/LastGraphSettings/PageBgColor", QStringLiteral("#ffffffff"));
    st.sync();
    {
        ApplicationWindow *w2 = newWindow148();
        CHECK148(w2->axesLineWidth == 3,
                 "148f: v8 frame width reset: " << w2->axesLineWidth);
        CHECK148(w2->majTicksLength == 9 && w2->minTicksLength == 5,
                 "148f: lengths chosen after v8 migration were reset: " << w2->majTicksLength
                                                                        << "/"
                                                                        << w2->minTicksLength);
        CHECK148(qRound(w2->plotAxesFont.pointSizeF()) == 15
                         && qRound(w2->plotNumbersFont.pointSizeF()) == 13
                         && qRound(w2->plotLegendFont.pointSizeF()) == 11
                         && qRound(w2->plotTitleFont.pointSizeF()) == 16,
                 "148f: v8 custom font sizes reset");
        CHECK148(w2->legendBackground.alpha() == 255,
                 "148f: v8 legend alpha reset: " << w2->legendBackground.alpha());
        CHECK148(w2->ticksLineWidth == 1, "148f: /Ticks/LineWidth not read: " << w2->ticksLineWidth);
        MultiLayer *mlC = makeGraph148(w2, QStringLiteral("TickWidthC148"));
        Graph *gc = mlC ? mlC->activeGraph() : nullptr;
        CHECK148(gc && gc->hasOwnTicksLinewidth() && gc->ticksLinewidth() == 1,
                 "148f: new graph did not get the default tick width: "
                         << (gc ? gc->ticksLinewidth() : -1));
        CHECK148(mlC && mlC->pageBackgroundColor() == QColor(Qt::white),
                 "148f: v8 explicit opaque white pageBg reset");
        deleteWindow148(w2);
    }

    // ---- 148h: ConfigDialog frame line width display, new-graph application & persistence ----
    st.setValue("/2DPlots/ToriGraphStyleVersion", 8);
    st.setValue("/2DPlots/General/AxesLineWidth", 1);
    st.setValue("/2DPlots/Ticks/MajTicksLength", 4);
    st.setValue("/2DPlots/Ticks/MinTicksLength", 2);
    st.setValue("/2DPlots/Ticks/LineWidth", 0);
    st.setValue("/2DPlots/Legend/Transparency", 0);
    st.setValue("/2DPlots/LastGraphSettings/HasSettings", false);
    st.sync();
    {
        ApplicationWindow *w3 = newWindow148();
        CHECK148(w3->axesLineWidth == 1 && w3->ticksLineWidth == 0,
                 "148h: initial line widths " << w3->axesLineWidth << "/" << w3->ticksLineWidth);
        MultiLayer *mlExisting = makeGraph148(w3, QStringLiteral("CfgExisting148"));
        Graph *gExisting = mlExisting ? mlExisting->activeGraph() : nullptr;
        CHECK148(mlExisting && gExisting, "148h: existing graph not created");
        if (mlExisting && gExisting) {
            gExisting->setAxesLinewidth(5);
            w3->activateSubWindow(mlExisting);

            ConfigDialog dlg(w3);
            auto *frameBox =
                    dlg.findChild<QSpinBox *>(QStringLiteral("ConfigDefaultFrameLineWidth"));
            auto *tickBox =
                    dlg.findChild<QSpinBox *>(QStringLiteral("ConfigDefaultTickLineWidth"));
            auto *applyOpenChk = dlg.findChild<QCheckBox *>(
                    QStringLiteral("ConfigApplyFrameWidthToOpenGraphs"));
            CHECK148(frameBox && tickBox && applyOpenChk,
                     "148h: ConfigDialog frame/tick controls missing");
            if (frameBox && tickBox && applyOpenChk) {
                CHECK148(frameBox->value() == w3->axesLineWidth,
                         "148h: ConfigDefaultFrameLineWidth value " << frameBox->value()
                                                                    << " != " << w3->axesLineWidth);
                CHECK148(frameBox->minimum() == int(std::ceil(PlotStyleLimits::kAxisLineWidthMin))
                                 && frameBox->maximum() >= int(PlotStyleLimits::kAxisLineWidthMax),
                         "148h: unexpected frame spin range " << frameBox->minimum() << ".."
                                                              << frameBox->maximum());
                CHECK148(frameBox->suffix() == QStringLiteral(" px")
                                 && frameBox->text().endsWith(QStringLiteral(" px")),
                         "148h: frame spin missing ' px' suffix: " << frameBox->text().toStdString());
                CHECK148(tickBox->suffix() == QStringLiteral(" px"),
                         "148h: tick spin missing ' px' suffix: "
                                 << tickBox->suffix().toStdString());
                CHECK148(!applyOpenChk->isChecked(),
                         "148h: ConfigApplyFrameWidthToOpenGraphs should default to unchecked");

                frameBox->setValue(4);
                dlg.apply();
                pump148(40);

                CHECK148(w3->axesLineWidth == 4,
                         "148h: app->axesLineWidth not updated to 4: " << w3->axesLineWidth);
                CHECK148(gExisting->plotWidget()->axesLinewidth() == 5,
                         "148h: existing graph was modified while checkbox was unchecked: "
                                 << gExisting->plotWidget()->axesLinewidth());

                MultiLayer *mlNew = makeGraph148(w3, QStringLiteral("CfgNew148"));
                Graph *gNew = mlNew ? mlNew->activeGraph() : nullptr;
                CHECK148(gNew && gNew->plotWidget()->axesLinewidth() == 4,
                         "148h: newly created graph did not get width 4: "
                                 << (gNew ? gNew->plotWidget()->axesLinewidth() : -1));

                // Save settings while the existing graph (width 5) is active: must not clobber 4.
                w3->activateSubWindow(mlExisting);
                w3->saveSettings();
                st.sync();
            }
        }
        deleteWindow148(w3);

        ApplicationWindow *w4 = newWindow148();
        CHECK148(w4->axesLineWidth == 4,
                 "148h: AxesLineWidth clobbered after saveSettings/reload: " << w4->axesLineWidth);
        MultiLayer *mlOpen = makeGraph148(w4, QStringLiteral("CfgOpen148"));
        Graph *gOpen = mlOpen ? mlOpen->activeGraph() : nullptr;
        CHECK148(mlOpen && gOpen && gOpen->plotWidget()->axesLinewidth() == 4,
                 "148h: reloaded new graph did not inherit width 4: "
                         << (gOpen ? gOpen->plotWidget()->axesLinewidth() : -1));

        // ---- 148i: Apply frame & tick line widths to open graphs immediately ----------------
        if (mlOpen && gOpen) {
            mlOpen->show();
            mlOpen->resize(520, 480);
            setAllTicks148(gOpen, ScaleDraw::In);
            gOpen->setAxesLinewidth(1);
            gOpen->setTicksLinewidth(0);
            pump148();

            const CanvasProbe148 beforeOpen = probeCanvas148(gOpen);
            CHECK148(beforeOpen.frame > 0,
                     "148i: could not probe initial canvas frame (" << beforeOpen.frame << ")");

            ConfigDialog dlg2(w4);
            auto *frameBox2 =
                    dlg2.findChild<QSpinBox *>(QStringLiteral("ConfigDefaultFrameLineWidth"));
            auto *tickBox2 =
                    dlg2.findChild<QSpinBox *>(QStringLiteral("ConfigDefaultTickLineWidth"));
            auto *applyOpenChk2 = dlg2.findChild<QCheckBox *>(
                    QStringLiteral("ConfigApplyFrameWidthToOpenGraphs"));
            CHECK148(frameBox2 && tickBox2 && applyOpenChk2,
                     "148i: ConfigDialog controls missing");
            if (frameBox2 && tickBox2 && applyOpenChk2) {
                frameBox2->setValue(6);
                tickBox2->setValue(3);
                applyOpenChk2->setChecked(true);
                dlg2.accept();
                pump148(120);

                CHECK148(w4->axesLineWidth == 6 && w4->ticksLineWidth == 3,
                         "148i: app line widths not updated: " << w4->axesLineWidth << "/"
                                                               << w4->ticksLineWidth);
                CHECK148(gOpen->plotWidget()->axesLinewidth() == 6,
                         "148i: open graph frame width not updated to 6: "
                                 << gOpen->plotWidget()->axesLinewidth());
                CHECK148(gOpen->hasOwnTicksLinewidth() && gOpen->ticksLinewidth() == 3,
                         "148i: open graph tick width not updated to 3: "
                                 << gOpen->ticksLinewidth());
                const CanvasProbe148 afterOpen = probeCanvas148(gOpen);
                CHECK148(afterOpen.frame >= beforeOpen.frame + 3,
                         "148i: open graph rendered frame did not thicken: 1 px -> "
                                 << beforeOpen.frame << " px, 6 px -> " << afterOpen.frame
                                 << " px");
            }
        }
        deleteWindow148(w4);
    }

    // ---- 148j: JSON-RPC graph.get_info & graph.set_axis axes_linewidth / ticks_linewidth ---
    {
        st.setValue("/2DPlots/ToriGraphStyleVersion", 8);
        st.setValue("/2DPlots/General/AxesLineWidth", 1);
        st.setValue("/2DPlots/Ticks/LineWidth", 0);
        st.setValue("/2DPlots/LastGraphSettings/HasSettings", false);
        st.sync();
        ApplicationWindow *w5 = newWindow148();
        MultiLayer *mlRpc = makeGraph148(w5, QStringLiteral("RpcFrame148"));
        Graph *gRpc = mlRpc ? mlRpc->activeGraph() : nullptr;
        PythonAutomationServer srv(w5);
        CHECK148(mlRpc && gRpc, "148j: RPC test graph not created");
        if (mlRpc && gRpc) {
            auto callRpc148 = [&srv](const QString &method, const QJsonObject &params) {
                static int reqId = 14800;
                QJsonObject req;
                req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                req[QStringLiteral("id")] = ++reqId;
                req[QStringLiteral("method")] = method;
                req[QStringLiteral("params")] = params;
                return srv.handleRpcRequest(req);
            };

            QJsonObject pInfo;
            pInfo[QStringLiteral("graph")] = mlRpc->name();
            const QJsonObject rInfo = callRpc148(QStringLiteral("graph.get_info"), pInfo);
            const QJsonArray layers =
                    rInfo.value(QStringLiteral("result")).toObject().value(QStringLiteral("layers")).toArray();
            const QJsonObject l0 = layers.isEmpty() ? QJsonObject() : layers.at(0).toObject();
            const QJsonObject xAx =
                    l0.value(QStringLiteral("axes")).toObject().value(QStringLiteral("x")).toObject();
            CHECK148(l0.value(QStringLiteral("axes_linewidth")).toInt(-1) == 1
                             && l0.value(QStringLiteral("ticks_linewidth")).toInt(-1) == 1
                             && !l0.value(QStringLiteral("has_own_ticks_linewidth")).toBool(true)
                             && xAx.value(QStringLiteral("axes_linewidth")).toInt(-1) == 1,
                     "148j: graph.get_info missing axes_linewidth/ticks_linewidth");

            QJsonObject pSet;
            pSet[QStringLiteral("graph")] = mlRpc->name();
            pSet[QStringLiteral("axis")] = QStringLiteral("x");
            pSet[QStringLiteral("axes_linewidth")] = 4;
            const QJsonObject rSet = callRpc148(QStringLiteral("graph.set_axis"), pSet);
            const QJsonObject resSet = rSet.value(QStringLiteral("result")).toObject();
            CHECK148(resSet.value(QStringLiteral("ok")).toBool(false)
                             && resSet.value(QStringLiteral("axes_linewidth")).toInt(-1) == 4
                             && resSet.value(QStringLiteral("ticks_linewidth")).toInt(-1) == 4
                             && gRpc->plotWidget()->axesLinewidth() == 4
                             && !gRpc->hasOwnTicksLinewidth(),
                     "148j: graph.set_axis axes_linewidth=4 failed");

            if (QUndoStack *us = mlRpc->undoStack()) {
                us->undo();
                pump148(40);
                gRpc = mlRpc->activeGraph();
                CHECK148(gRpc && gRpc->plotWidget() && gRpc->plotWidget()->axesLinewidth() == 1,
                         "148j: undo did not restore axes_linewidth: "
                                 << (gRpc && gRpc->plotWidget()
                                             ? gRpc->plotWidget()->axesLinewidth()
                                             : -1));
                us->redo();
                pump148(40);
                gRpc = mlRpc->activeGraph();
                CHECK148(gRpc && gRpc->plotWidget() && gRpc->plotWidget()->axesLinewidth() == 4,
                         "148j: redo did not reapply axes_linewidth: "
                                 << (gRpc && gRpc->plotWidget()
                                             ? gRpc->plotWidget()->axesLinewidth()
                                             : -1));
            }

            QJsonObject pTick;
            pTick[QStringLiteral("graph")] = mlRpc->name();
            pTick[QStringLiteral("axis")] = QStringLiteral("x");
            pTick[QStringLiteral("ticks_linewidth")] = 2;
            const QJsonObject rTick = callRpc148(QStringLiteral("graph.set_axis"), pTick);
            const QJsonObject resTick = rTick.value(QStringLiteral("result")).toObject();
            gRpc = mlRpc->activeGraph();
            CHECK148(resTick.value(QStringLiteral("ticks_linewidth")).toInt(-1) == 2
                             && resTick.value(QStringLiteral("has_own_ticks_linewidth")).toBool(false)
                             && gRpc && gRpc->hasOwnTicksLinewidth()
                             && gRpc->ticksLinewidth() == 2,
                     "148j: graph.set_axis ticks_linewidth=2 failed");

            pTick[QStringLiteral("ticks_linewidth")] = 0;
            const QJsonObject rTickReset = callRpc148(QStringLiteral("graph.set_axis"), pTick);
            const QJsonObject resReset = rTickReset.value(QStringLiteral("result")).toObject();
            gRpc = mlRpc->activeGraph();
            CHECK148(resReset.value(QStringLiteral("ticks_linewidth")).toInt(-1) == 4
                             && !resReset.value(QStringLiteral("has_own_ticks_linewidth")).toBool(true)
                             && gRpc && !gRpc->hasOwnTicksLinewidth(),
                     "148j: graph.set_axis ticks_linewidth=0 did not follow frame");

            QJsonObject pBad;
            pBad[QStringLiteral("graph")] = mlRpc->name();
            pBad[QStringLiteral("axis")] = QStringLiteral("x");
            pBad[QStringLiteral("axes_linewidth")] = 0;
            const QJsonObject rBad = callRpc148(QStringLiteral("graph.set_axis"), pBad);
            CHECK148(rBad.contains(QStringLiteral("error")),
                     "148j: out-of-range axes_linewidth=0 did not return RPC error");

            // ---- 148k: on-screen white paper vs transparent PNG export ----------------------
            mlRpc->show();
            mlRpc->resize(520, 480);
            pump148();
            CHECK148(mlRpc->pageBackgroundColor() == QColor(255, 255, 255, 0),
                     "148k: pageBackgroundColor not transparent");
            if (QWidget *cw = mlRpc->canvasWidget()) {
                const QImage screenImg =
                        cw->grab().toImage().convertToFormat(QImage::Format_ARGB32);
                const QColor px = screenImg.pixelColor(1, 1);
                CHECK148(px.red() == 255 && px.green() == 255 && px.blue() == 255
                                 && px.alpha() == 255,
                         "148k: on-screen canvas paper not white: rgba=("
                                 << px.red() << "," << px.green() << "," << px.blue() << ","
                                 << px.alpha() << ")");
            }
            const QString pngPath = tmp.filePath(QStringLiteral("opaque_148k.png"));
            QString pngErr;
            CHECK148(mlRpc->exportImageChecked(pngPath, -1, false, 96, &pngErr),
                     "148k: opaque PNG export failed: " << pngErr.toStdString());
            const QImage pngImg(pngPath);
            CHECK148(!pngImg.isNull() && !pngImg.hasAlphaChannel()
                             && pngImg.pixelColor(0, 0) == QColor(255, 255, 255, 255),
                     "148k: opaque PNG corner pixel not opaque white");

            const QString pngTransPath = tmp.filePath(QStringLiteral("transparent_148k.png"));
            CHECK148(mlRpc->exportImageChecked(pngTransPath, -1, true, 96, &pngErr),
                     "148k: transparent PNG export failed: " << pngErr.toStdString());
            const QImage pngTransImg(pngTransPath);
            CHECK148(!pngTransImg.isNull() && pngTransImg.hasAlphaChannel()
                             && pngTransImg.pixelColor(0, 0).alpha() == 0,
                     "148k: transparent PNG corner pixel not transparent (alpha="
                             << (pngTransImg.isNull() ? -1 : pngTransImg.pixelColor(0, 0).alpha())
                             << ")");
        }

        // ---- 148l: Unified 1px/4px/2px axis defaults across Plot, style presets, and samples --
        {
            std::unique_ptr<Plot> barePlot(new Plot());
            CHECK148(barePlot->axesLinewidth() == 1 && barePlot->majorTickLength() == 4
                             && barePlot->minorTickLength() == 2 && !barePlot->hasOwnTicksLinewidth(),
                     "148l: bare Plot constructor defaults: lw="
                             << barePlot->axesLinewidth() << " ticks=" << barePlot->majorTickLength()
                             << "/" << barePlot->minorTickLength());

            if (mlRpc) {
                if (auto *mdi = w5->findChild<QMdiArea *>())
                    mdi->setActiveSubWindow(mlRpc);
                pump148(30);
                w5->addZoomInsetLayer();
                for (const char *pid : { "isij_85mm", "slide_28pt", "lab_slide_83mm",
                                         "journal_2col_175mm" }) {
                    CHECK148(mlRpc->applyStylePresetById(QString::fromLatin1(pid)),
                             "148l: preset missing: " << pid);
                    for (Graph *lg : mlRpc->layersList()) {
                        if (!lg || !lg->plotWidget())
                            continue;
                        CHECK148(lg->plotWidget()->axesLinewidth() == 1
                                         && lg->majorTickLength() == 4
                                         && lg->minorTickLength() == 2
                                         && !lg->hasOwnTicksLinewidth() && !lg->framed()
                                         && lg->axesBackbones(),
                                 "148l: preset " << pid << " axis settings drifted: lw="
                                                 << lg->plotWidget()->axesLinewidth()
                                                 << " ticks=" << lg->majorTickLength() << "/"
                                                 << lg->minorTickLength()
                                                 << " ownTick=" << lg->hasOwnTicksLinewidth()
                                                 << " framed=" << lg->framed());
                    }
                }
            }

            for (const char *sKey : { "intro_simple_xy", "tensile_alznmg", "weibull_ceramics",
                                      "tds_hydrogen_3rates", "xrd_aged_alloy" }) {
                MultiLayer *sml = CurveMathTools::loadSampleDataset(
                        w5, QString::fromLatin1(sKey), true);
                CHECK148(sml && !sml->layersList().isEmpty(),
                         "148l: sample project failed: " << sKey);
                if (sml) {
                    for (Graph *lg : sml->layersList()) {
                        if (!lg || !lg->plotWidget())
                            continue;
                        CHECK148(lg->plotWidget()->axesLinewidth() == 1
                                         && lg->majorTickLength() == 4
                                         && lg->minorTickLength() == 2
                                         && !lg->hasOwnTicksLinewidth() && !lg->framed()
                                         && lg->axesBackbones(),
                                 "148l: sample " << sKey << " axis defaults mismatch: lw="
                                                 << lg->plotWidget()->axesLinewidth()
                                                 << " ticks=" << lg->majorTickLength() << "/"
                                                 << lg->minorTickLength()
                                                 << " ownTick=" << lg->hasOwnTicksLinewidth()
                                                 << " framed=" << lg->framed());
                    }
                }
            }
        }

        // ---- 148m: Per-user axis frame presets (JSON, AxesDialog, menu, PlotDialog) ----------
        {
            QFile::remove(Graph::userFramePresetsFilePath());
            MultiLayer *mlUser = makeGraph148(w5, QStringLiteral("UserFrame148"));
            Graph *gu = mlUser ? mlUser->activeGraph() : nullptr;
            CHECK148(mlUser && gu, "148m: failed to create test graph");
            if (mlUser && gu) {
                gu->applyFramePreset(Graph::FrameBoxPlainOpposite);
                gu->setAxesLinewidth(3);
                gu->setTicksLength(5, 9);
                gu->setTicksLinewidth(2);

                const QString presetName = QStringLiteral("Lab Test 3px Frame");
                AxesDialog axDlg;
                axDlg.setGraph(gu);
                CHECK148(axDlg.addUserFramePresetWithName(presetName),
                         "148m: AxesDialog::addUserFramePresetWithName failed");

                auto *list = axDlg.findChild<QListWidget *>(
                        QStringLiteral("AxesDialogUserFramePresetsList"));
                CHECK148(list && list->count() == 1 && list->item(0)->text() == presetName,
                         "148m: user preset missing from AxesDialog list");

                Graph::UserFramePreset saved;
                CHECK148(Graph::findUserFramePreset(presetName, &saved)
                                 && saved.axesLineWidth == 3 && saved.majorTicksLength == 9
                                 && saved.minorTicksLength == 5 && saved.ticksLineWidth == 2,
                         "148m: saved user frame preset JSON values mismatch");

                // Mutate graph to Open L 1px, then re-apply via AxesDialog list + Undo
                gu->applyFramePreset(Graph::FrameOpenL);
                gu->setAxesLinewidth(1);
                gu->setTicksLength(2, 4);
                gu->setTicksLinewidth(0);

                AxesDialog axDlg2;
                axDlg2.setGraph(gu);
                auto *list2 = axDlg2.findChild<QListWidget *>(
                        QStringLiteral("AxesDialogUserFramePresetsList"));
                CHECK148(list2 && list2->count() == 1, "148m: persisted user preset not reloaded");
                if (list2 && list2->count() == 1) {
                    QListWidgetItem *it = list2->item(0);
                    list2->setCurrentItem(it);
                    emit list2->itemClicked(it);
                    CHECK148(axDlg2.updatePlot(), "148m: AxesDialog updatePlot failed");
                    CHECK148(gu->plotWidget()->axesLinewidth() == 3 && gu->majorTickLength() == 9
                                     && gu->minorTickLength() == 5 && gu->ticksLinewidth() == 2,
                             "148m: AxesDialog user preset not applied to graph");
                    if (mlUser->undoStack() && mlUser->undoStack()->canUndo()) {
                        mlUser->undoStack()->undo();
                        pump148(30);
                        gu = mlUser->activeGraph();
                        CHECK148(gu && gu->plotWidget()->axesLinewidth() == 1
                                         && gu->majorTickLength() == 4,
                                 "148m: AxesDialog user preset Undo failed");
                    }
                }

                // Apply via ApplicationWindow Format -> Frame Presets menu
                gu = mlUser->activeGraph();
                gu->applyFramePreset(Graph::FrameOpenL);
                gu->setAxesLinewidth(1);
                gu->setTicksLength(2, 4);
                w5->show();
                mlUser->show();
                if (auto *mdi = w5->findChild<QMdiArea *>())
                    mdi->setActiveSubWindow(mlUser);
                pump148(40);
                // Find the menu containing actionAddUserFramePreset
                QAction *addMenuAct =
                        w5->findChild<QAction *>(QStringLiteral("actionAddUserFramePreset"));
                CHECK148(addMenuAct != nullptr, "148m: actionAddUserFramePreset missing");
                QMenu *parentMenu = nullptr;
                for (QMenu *m : w5->findChildren<QMenu *>()) {
                    if (m && m->actions().contains(addMenuAct)) {
                        parentMenu = m;
                        break;
                    }
                }
                CHECK148(parentMenu != nullptr, "148m: framePresetsMenu not found");
                if (parentMenu) {
                    emit parentMenu->aboutToShow();
                    QAction *userAct = nullptr;
                    for (QAction *a : parentMenu->actions()) {
                        if (a && a->text() == presetName) {
                            userAct = a;
                            break;
                        }
                    }
                    CHECK148(userAct != nullptr, "148m: user preset missing in framePresetsMenu");
                    if (userAct) {
                        userAct->trigger();
                        pump148(30);
                        gu = mlUser->activeGraph();
                        CHECK148(gu && gu->plotWidget()->axesLinewidth() == 3
                                         && gu->majorTickLength() == 9,
                                 "148m: framePresetsMenu trigger did not apply user preset");
                    }
                }

                // Apply via PlotDialog Frame Presets combo
                gu = mlUser->activeGraph();
                gu->applyFramePreset(Graph::FrameOpenL);
                gu->setAxesLinewidth(1);
                gu->setTicksLength(2, 4);
                PlotDialog pd(true, w5);
                pd.setMultiLayer(mlUser);
                pd.show();
                pump148(40);
                if (QTreeWidget *tree = pd.findChild<QTreeWidget *>()) {
                    tree->expandAll();
                    QList<QTreeWidgetItem *> allItems =
                            tree->findItems(QString(), Qt::MatchContains | Qt::MatchRecursive);
                    for (QTreeWidgetItem *ti : allItems) {
                        if (ti && ti->type() == LayerItem::LayerTreeItem) {
                            tree->setCurrentItem(ti);
                            break;
                        }
                    }
                    pump148(20);
                }
                auto *combo = pd.findChild<QComboBox *>(
                        QStringLiteral("PlotDialogFramePresetCombo"));
                CHECK148(combo && combo->findText(presetName) >= 0,
                         "148m: user preset missing in PlotDialogFramePresetCombo");
                if (combo) {
                    combo->setCurrentIndex(combo->findText(presetName));
                    bool okPd = false;
                    QMetaObject::invokeMethod(&pd, "acceptParams", Qt::DirectConnection,
                                              Q_RETURN_ARG(bool, okPd));
                    pump148(60);
                    gu = mlUser->activeGraph();
                    CHECK148(okPd && gu && gu->plotWidget()->axesLinewidth() == 3
                                     && gu->majorTickLength() == 9,
                             "148m: PlotDialogFramePresetCombo did not apply user preset");
                }

                CHECK148(Graph::deleteUserFramePreset(saved.id),
                         "148m: Graph::deleteUserFramePreset failed");
                CHECK148(Graph::listUserFramePresets().isEmpty(),
                         "148m: user preset still present after delete");
            }
            QFile::remove(Graph::userFramePresetsFilePath());
        }
        deleteWindow148(w5);
    }

    // ---- 148n: Axis break diagonal slashes are antialiased and unclipped outside canvas ----
    {
        ApplicationWindow *wBrk = newWindow148();
        wBrk->resize(1000, 800);
        wBrk->show();
        MultiLayer *mlBrk = makeGraph148(wBrk, QStringLiteral("BreakRender148"));
        Graph *gBrk = mlBrk ? mlBrk->activeGraph() : nullptr;
        CHECK148(mlBrk && gBrk && gBrk->plotWidget(), "148n: test graph not created");
        if (mlBrk && gBrk && gBrk->plotWidget()) {
            mlBrk->applyStylePresetById(QStringLiteral("isij_85mm"));
            gBrk->setScale(QwtPlot::yLeft, 0.0, 650.0);
            Graph::AxisBreakSpec brk;
            brk.enabled = true;
            brk.breakFrom = 220.0;
            brk.breakTo = 280.0;
            brk.positionPct = 0.5;
            gBrk->setAxisBreak(QwtPlot::yLeft, brk);
            mlBrk->show();
            pump148(180);

            Plot *plt = gBrk->plotWidget();
            QwtPlotCanvas *cv = plt->canvas();
            CHECK148(plt->hasAnyAxisBreak(), "148n: hasAnyAxisBreak() expected true");
            CHECK148(cv && cv->width() > 40 && cv->height() > 40,
                     "148n: canvas geometry unexpectedly empty");
            if (cv) {
                const QRect cvRect = cv->geometry();
                bool foundWiderOverlay = false;
                for (QObject *chObj : plt->children()) {
                    QWidget *chw = qobject_cast<QWidget *>(chObj);
                    if (chw && chw != cv && chw->isVisible()
                        && chw->geometry().width() > cvRect.width()
                        && chw->geometry().contains(cvRect)) {
                        foundWiderOverlay = true;
                        break;
                    }
                }
                CHECK148(foundWiderOverlay,
                         "148n: visible outside-canvas overlay widget expected for break slashes");

                const int brkY = cvRect.top() + plt->canvasMap(QwtPlot::yLeft).transform(220.0);
                const QImage shot = plt->grab().toImage().convertToFormat(QImage::Format_ARGB32);
                int aaPixels = 0;
                bool darkOutside = false;
                bool darkInside = false;
                const int yLo = qMax(0, brkY - 12);
                const int yHi = qMin(shot.height() - 1, brkY + 12);
                const int xLo = qMax(0, cvRect.left() - 10);
                const int xHi = qMin(shot.width() - 1, cvRect.left() + 10);
                for (int y = yLo; y <= yHi; ++y) {
                    for (int x = xLo; x <= xHi; ++x) {
                        const int gray = qGray(shot.pixel(x, y));
                        if (gray > 20 && gray < 235 && x != cvRect.left())
                            ++aaPixels;
                        if (gray < 140) {
                            if (x < cvRect.left())
                                darkOutside = true;
                            else if (x > cvRect.left() + 1)
                                darkInside = true;
                        }
                    }
                }
                CHECK148(aaPixels >= 2,
                         "148n: expected antialiased intermediate gray pixels on break slashes, got "
                                 << aaPixels);
                CHECK148(darkOutside && darkInside,
                         "148n: break slashes must render symmetrically outside and inside canvas "
                         "(darkOutside="
                                 << darkOutside << ", darkInside=" << darkInside << ")");
            }

            brk.enabled = false;
            gBrk->setAxisBreak(QwtPlot::yLeft, brk);
            pump148(80);
            CHECK148(!plt->hasAnyAxisBreak(), "148n: hasAnyAxisBreak() expected false after clear");
        }
        deleteWindow148(wBrk);
    }

    if (g148Failures == 0)
        std::cout << "[PASS] Suite 148 tick / frame line width passed" << std::endl;
    return g148Failures == 0 ? 0 : 1;
}

/***************************************************************************
    File                 : ole_test_suites_247.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 247: drawing, scales and export of figures (review rounds 11 and 12).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ExtraPlotTypes.h"
#include "Graph.h"
#include "Graph3D.h"
#include "GraphStatsAndSurfaceFit.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "MultiPeakFit.h"
#include "Plot.h"
#include "QwtHistogram.h"
#include "Table.h"
#include "core/Project.h"
#include "core/column/Column.h"

#include <QElapsedTimer>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QUndoStack>

#include <limits>

namespace {
int g247Failures = 0;

void check247(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g247Failures;
    std::cerr << "Suite 247 FAIL: " << what.toStdString() << std::endl;
}

void pump247(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win247
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win247(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump247();
    }
    ~Win247()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};

//! A worksheet with the names \a names in its X column and the values \a columns after it.
Table *table247(ApplicationWindow *w, const QStringList &names, const QVector<QVector<double>> &columns)
{
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("S247T")), names.size(),
                           columns.size() + 1);
    t->setColumnType(0, SciDAVis::ColumnMode::Text);
    for (int r = 0; r < names.size(); ++r)
        t->setText(r, 0, names[r]);
    t->setColName(0, QStringLiteral("Alloy"));
    for (int c = 0; c < columns.size(); ++c) {
        t->setColName(c + 1, QStringLiteral("V%1").arg(c + 1));
        t->setColPlotDesignation(c + 1, SciDAVis::Y);
        for (int r = 0; r < columns[c].size(); ++r) {
            if (std::isfinite(columns[c][r]))
                t->setCell(r, c + 1, columns[c][r]);
        }
    }
    w->activateSubWindow(t);
    t->selectAll();
    return t;
}

Graph *shown247(ApplicationWindow *w)
{
    MultiLayer *ml = qobject_cast<MultiLayer *>(w->activeWindow());
    return ml ? ml->activeGraph() : nullptr;
}

// 247a (R11-chartzoo-5): the legend of a pie from the menu ends above the pie
void pieLegend247(ApplicationWindow *w)
{
    for (int n : { 7, 14, 20 }) {
        QStringList names;
        QVector<double> v;
        for (int i = 0; i < n; ++i) {
            names << QStringLiteral("Element %1").arg(i);
            v << i + 1.0;
        }
        Table *t = table247(w, names, { v });
        t->deselectAll();
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Pie);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check247(g && g->legend(), "247a: pie with a legend");
        if (!g || !g->legend())
            continue;
        const QRect box = g->legend()->rect();
        const QSize canvas = g->plotWidget()->canvas()->size();
        check247(box.bottom() <= 0.71 * canvas.height() && box.width() <= canvas.width(),
                 QStringLiteral("247a: %1 slices, legend %2 x %3 on a canvas of %4 x %5")
                         .arg(n).arg(box.width()).arg(box.bottom()).arg(canvas.width())
                         .arg(canvas.height()));
        check247(n > 7 || g->legend()->numColumns() == 1, "247a: few slices keep one column");
    }
}

// 247b (R11 lead-9): the X axis of a stacked area has the title of its text column
void stackedArea247(ApplicationWindow *w)
{
    table247(w, { "p", "q", "r" }, { { 1, 2, 3 }, { 3, 2, 1 } });
    w->plotStackedArea();
    Graph *g = shown247(w);
    check247(g && g->curves() == 2 && g->axisTitle(QwtPlot::xBottom) == QLatin1String("Alloy"),
             "247b: X title '" + (g ? g->axisTitle(QwtPlot::xBottom) : QString()) + "'");
}

// 247c (R11-regr10-4, lead-10): what a plot leaves out is said in the status bar
void leftOut247(ApplicationWindow *w)
{
    const double none = std::numeric_limits<double>::quiet_NaN();
    Table *t = table247(w, { "p", "q", "r" }, { { 1, 2, 3 }, { none, none, none }, { 3, 2, 4 } });
    w->statusBar()->clearMessage();
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2), t->colName(3) }, Graph::Box);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check247(g && g->curves() == 2, "247c: two boxes");
    check247(w->statusBar()->currentMessage().contains(t->colName(2)),
             "247c: box plot, message '" + w->statusBar()->currentMessage() + "'");

    t = table247(w, { "p", "q", "r", "s" }, { { 5, -3, 2, 1 } });
    w->statusBar()->clearMessage();
    w->plotPareto();
    g = shown247(w);
    check247(g && g->curves() == 2 && g->curve(0)->dataSize() == 3, "247c: three bars");
    check247(w->statusBar()->currentMessage().endsWith(QLatin1String("1"))
                     || w->statusBar()->currentMessage().contains(QStringLiteral("1 個")),
             "247c: pareto chart, message '" + w->statusBar()->currentMessage() + "'");
}

// 247d (R11-regr10-4): a copy for a table whose columns have no values
void clone247(ApplicationWindow *w)
{
    const double none = std::numeric_limits<double>::quiet_NaN();
    Table *t = table247(w, { "p", "q" }, { { 1, 2 }, { 3, 4 } });
    Table *u = table247(w, { "p", "q" }, { { none, none }, { 5, 6 } });
    MultiLayer *both = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::VerticalBars);
    MultiLayer *first = w->multilayerPlot(t, { t->colName(1) }, Graph::VerticalBars);
    ApplicationWindow::BatchCloneColumns columns;
    MultiLayer *copy = both ? w->batchCloneGraphToTable(both, u, &columns) : nullptr;
    check247(copy && copy->activeGraph()->curves() == 1 && columns.missing.isEmpty()
                     && columns.empty == QStringList(QStringLiteral("V1")),
             "247d: the curve without points is left out: " + columns.empty.join(' ') + " / "
                     + columns.missing.join(' '));
    const int windows = w->windowsList().size();
    columns = ApplicationWindow::BatchCloneColumns();
    check247(first && !w->batchCloneGraphToTable(first, u, &columns)
                     && columns.empty == QStringList(QStringLiteral("V1"))
                     && w->windowsList().size() == windows,
             "247d: no graph without any point");
    // the same table: a copy shows what the original shows
    MultiLayer *of = w->multilayerPlot(u, { u->colName(2) }, Graph::VerticalBars);
    columns = ApplicationWindow::BatchCloneColumns();
    check247(of && w->batchCloneGraphToTable(of, u, &columns) && columns.empty.isEmpty(),
             "247d: copy for the same table");
}

// 247e (R11-chartzoo-8): 0 is on the Z axis of 3D bars only while it is linear and automatic
void bars3D247(ApplicationWindow *w)
{
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("S247B")), 3, 3);
    for (int r = 0; r < 3; ++r) {
        t->setCell(r, 0, r + 1.0);
        t->setCell(r, 1, 1.0);
        t->setCell(r, 2, r + 2.0);
    }
    Graph3D *g = w->dataPlotXYZ(t, 0, 1, 2, Graph3D::Bars);
    check247(g, "247e: 3D bars");
    if (!g)
        return;
    auto z = [&](const Graph3D *plot) {
        const QStringList l = const_cast<Graph3D *>(plot)->scaleLimits().mid(10, 5);
        return l.value(0) + ".." + l.value(1);
    };
    check247(z(g) == QLatin1String("0..4"), "247e: bars " + z(g));
    QStringList axis = g->scaleLimits().mid(10, 5);
    axis[4] = QStringLiteral("1"); // the values are exponents: a bar has no 0 to start from
    g->updateScale(2, axis);
    check247(z(g) == QLatin1String("2..4"), "247e: logarithmic " + z(g));
    axis = g->scaleLimits().mid(10, 5);
    axis[4] = QStringLiteral("0");
    g->updateScale(2, axis);
    check247(z(g) == QLatin1String("0..4"), "247e: linear again " + z(g));

    const double height = g->zScale() * 4.0;
    g->setPointsMesh();
    check247(z(g) == QLatin1String("2..4"), "247e: points " + z(g));
    check247(std::fabs(g->zScale() * 2.0 - height) < 1e-6 * height, "247e: the box keeps its height");
    g->setBarsPlot();

    // A range set by the user and given back
    axis = g->scaleLimits().mid(10, 5);
    axis[0] = QStringLiteral("2");
    g->updateScale(2, axis);
    g->setAutoRange(2);
    check247(z(g) == QLatin1String("0..4"), "247e: automatic again " + z(g));
    g->askOnCloseEvent(false);
}
//! The histogram \a c of \a g with a curve over it, as plot_histogram(overlay_pdf=True) makes it.
//! With \a bins the curve is the one for the bins of that histogram.
DataCurve *pdfOver247(ApplicationWindow *w, Graph *g, int c, bool linked, QwtHistogram *bins = nullptr)
{
    auto *h = dynamic_cast<QwtHistogram *>(g->curve(c));
    QVector<double> x, y;
    if (!h || !ExtraPlotTypes::histogramPdf(bins ? bins : h, false, x, y))
        return nullptr;
    auto *cx = new Column(QStringLiteral("X"), SciDAVis::ColumnMode::Numeric);
    auto *cy = new Column(QStringLiteral("PDF"), SciDAVis::ColumnMode::Numeric);
    cx->setPlotDesignation(SciDAVis::X);
    cy->setPlotDesignation(SciDAVis::Y);
    cy->setComment(QStringLiteral("Normal PDF"));
    cx->replaceValues(0, x);
    cy->replaceValues(0, y);
    Table *t = w->newHiddenTable(w->generateUniqueName(QStringLiteral("HistPdf")),
                                 QStringLiteral("HistogramPDF"), { cx, cy });
    g->insertCurve(t, t->colName(0), t->colName(1), Graph::Line, 0, x.size() - 1);
    auto *dc = dynamic_cast<DataCurve *>(g->curve(g->curves() - 1));
    if (dc && linked)
        g->addDerivedCurve(Graph::DerivedCurve::HistogramNormalPdf, dc, h);
    return dc;
}

double peak247(const QwtPlotCurve *c)
{
    double top = 0.0;
    for (int i = 0; c && i < c->dataSize(); ++i)
        top = qMax(top, c->y(i));
    return top;
}

//! Whether the curve \a c of \a g belongs to the bins that its histogram \a hist shows.
bool fitsBins247(Graph *g, int hist, int c)
{
    auto *h = dynamic_cast<QwtHistogram *>(g->curve(hist));
    QVector<double> x, y;
    return h && g->curve(c) && ExtraPlotTypes::histogramPdf(h, false, x, y)
            && std::fabs(*std::max_element(y.constBegin(), y.constEnd()) - peak247(g->curve(c)))
            < 1e-6 * peak247(g->curve(c));
}

Table *twoSamples247(ApplicationWindow *w)
{
    QStringList names;
    QVector<double> a, b;
    for (int i = 0; i < 40; ++i) {
        const double z = std::tan(1.2 * (i - 19.5) / 20.0); // many values near 0
        names << QString::number(i);
        a << z;
        b << 2.0 + 0.1 * z;
    }
    return table247(w, names, { a, b });
}

// 247f (R12-regr11draw-1, -2): each graph has the curves for its own bins
void copiedHistograms247(ApplicationWindow *w)
{
    Table *t = twoSamples247(w);
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Histogram);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!g || !pdfOver247(w, g, 0, true) || !pdfOver247(w, g, 1, true)) {
        check247(false, "247f: histograms with curves");
        return;
    }
    auto *copy = qobject_cast<MultiLayer *>(w->clone(ml));
    Graph *c = copy ? copy->activeGraph() : nullptr;
    check247(c && c->curves() == 4, "247f: clone");
    if (!c)
        return;
    c->removeCurve(1);
    check247(fitsBins247(c, 0, 1), "247f: the copy after a histogram was removed");
    check247(fitsBins247(g, 0, 2) && fitsBins247(g, 1, 3), "247f: the original keeps its curves");
    for (double v : { -9.0, 0.5, 14.0 }) {
        t->setCell(3, 1, v);
        check247(fitsBins247(g, 0, 2) && fitsBins247(g, 1, 3) && fitsBins247(c, 0, 1),
                 QStringLiteral("247f: after the value %1").arg(v));
    }
    w->project()->undoStack()->undo();
    check247(fitsBins247(g, 0, 2) && fitsBins247(g, 1, 3) && fitsBins247(c, 0, 1), "247f: undo");
    auto *second = qobject_cast<MultiLayer *>(w->clone(ml));
    t->setCell(3, 1, -7.0); // two graphs with the same bins
    check247(second && fitsBins247(second->activeGraph(), 0, 2) && fitsBins247(g, 0, 2),
             "247f: two graphs with the same bins");
}

// 247g (R12-regr11draw-3): curves over the histograms of a project from ToriGraph 1.1.0
void oldHistograms247(ApplicationWindow *w)
{
    Table *t = twoSamples247(w);
    const QStringList both { t->colName(1), t->colName(2) };
    QVector<MultiLayer *> single;
    for (const QString &col : both)
        single << w->multilayerPlot(t, { col }, Graph::Histogram);
    MultiLayer *ml = w->multilayerPlot(t, both, Graph::Histogram);
    for (int i = 0; i < 2; ++i) {
        auto *own = dynamic_cast<QwtHistogram *>(single[i]->activeGraph()->curve(0));
        check247(pdfOver247(w, ml->activeGraph(), i, false, own), "247g: curve of 1.1.0");
    }
    // a copy that has one histogram only shows its curve from the same table
    DataCurve *shared = dynamic_cast<DataCurve *>(ml->activeGraph()->curve(2));
    single[0]->activeGraph()->insertCurve(shared->table(), shared->xColumnName(),
                                          shared->title().text(), Graph::Line, 0,
                                          shared->dataSize() - 1);
    check247(!fitsBins247(ml->activeGraph(), 0, 2), "247g: the bins must differ");

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("old.sciprj"));
    check247(w->writeProjectFile(w->projectFolder(), path), "247g: save");
    ApplicationWindow *back = w->openProject(path);
    check247(back && back != w, "247g: open");
    if (!back || back == w)
        return;
    const auto graph = [back](MultiLayer *of) -> Graph * {
        for (MyWidget *win : back->windowsList()) {
            if (win->name() == of->name())
                return qobject_cast<MultiLayer *>(win) ? qobject_cast<MultiLayer *>(win)->activeGraph()
                                                       : nullptr;
        }
        return nullptr;
    };
    Graph *g = graph(ml), *one = graph(single[0]);
    check247(g && g->curves() == 4 && fitsBins247(g, 0, 2) && fitsBins247(g, 1, 3),
             "247g: bars and curves of the opened project");
    check247(one && one->curves() == 2 && fitsBins247(one, 0, 1), "247g: the graph with one histogram");
    if (Table *bt = back->table(t->name()))
        bt->setCell(3, 1, 11.0);
    check247(g && one && fitsBins247(g, 0, 2) && fitsBins247(one, 0, 1), "247g: after an edit");
    back->savedProject();
    back->setOleEmbeddedMode(true);
    delete back;
}

// 247h (round 12, carried): the normality test once more brings its curve and box up to date
void repeatedNormality247(ApplicationWindow *w)
{
    Table *t = twoSamples247(w);
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Histogram);
    Graph *g = ml->activeGraph();
    const auto run = [&](int col) {
        return GraphStatsAndSurfaceFit::runNormalityTest(w, t, t->colLabel(col), g);
    };
    const auto boxes = [&]() {
        QStringList texts;
        for (int key : g->textMarkerKeys()) {
            if (g->textMarker(key) && g->textMarker(key) != g->legend())
                texts << g->textMarker(key)->text();
        }
        return texts;
    };
    QwtPlotCurve *first = run(1).normalOverlayCurve;
    run(2);
    check247(g->curves() == 4 && boxes().size() == 2, "247h: two tests");
    // the bars of the tested column decide the height, also when they are not the first ones
    t->setCell(39, 2, 2.0);
    for (int r = 20; r < 40; ++r)
        t->column(1)->setInvalid(r, true);
    check247(run(1).normalOverlayCurve == first && run(2).normalOverlayCurve == g->curve(3),
             "247h: the curves of the last tests");
    const auto *hb = dynamic_cast<QwtHistogram *>(g->curve(1));
    const GraphStatsAndSurfaceFit::NormalityResult res = run(2);
    check247(hb && std::fabs(peak247(g->curve(3)) * res.sd * std::sqrt(2.0 * M_PI)
                             / (40.0 * hb->binSize()) - 1.0) < 0.01,
             "247h: height of the second curve");
    check247(g->curves() == 4 && boxes().size() == 2,
             QStringLiteral("247h: %1 curves, %2 boxes").arg(g->curves()).arg(boxes().size()));
    check247(boxes().join('|').contains(QStringLiteral("N = 20")), "247h: box " + boxes().join('|'));

    // a box that was deleted comes back, one with a text of the user stays
    for (int key : g->textMarkerKeys()) {
        if (g->textMarker(key)->text().contains(QStringLiteral("N = 20")))
            g->textMarker(key)->setText(QStringLiteral("mine"));
    }
    run(1);
    run(1);
    check247(g->curves() == 4 && boxes().size() == 3 && boxes().contains(QStringLiteral("mine")),
             "247h: text of the user, " + boxes().join('|'));
}

// 247i (R12-upgrade-1): a pie beside its legend keeps the page, and the legend its columns
void pieLegendOutside247(ApplicationWindow *w)
{
    for (int n : { 5, 12, -5 }) { // -5: on a page of one journal column
        const bool smallPage = n < 0;
        n = qAbs(n);
        QStringList names;
        QVector<double> v;
        for (int i = 0; i < n; ++i) {
            names << QStringLiteral("Sample %1").arg(i);
            v << 10.0 + i * 7 % 9;
        }
        Table *t = table247(w, names, { v });
        t->deselectAll();
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Pie);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (!g || !g->legend()) {
            check247(false, "247i: pie with a legend");
            continue;
        }
        if (smallPage) {
            ml->setPageSizePhysical(85.0, 85.0, MultiLayer::UnitMm, 300);
            ml->fitLayersToPage();
        }
        pump247();
        const QSize layer = g->size();
        const int columns = g->legend()->numColumns();
        const QString at = QStringLiteral("247i: %1 slices, ").arg(n);
        g->placeLegendAnchorWidenPage(Graph::LegendOutsideRight);
        pump247(120);
        const QSize canvas = g->plotWidget()->canvas()->size();
        const QRect box = g->legend()->rect();
        check247(g->height() == layer.height() && g->width() >= layer.width(),
                 at + QStringLiteral("layer %1 x %2, was %3 x %4").arg(g->width())
                         .arg(g->height()).arg(layer.width()).arg(layer.height()));
        check247(canvas.width() >= 0.3 * layer.width() && box.height() <= canvas.height(),
                 at + QStringLiteral("canvas %1 x %2, legend %3 x %4").arg(canvas.width())
                         .arg(canvas.height()).arg(box.width()).arg(box.height()));
        const QImage img = g->plotWidget()->canvas()->grab().toImage();
        int top = img.height(), bottom = -1;
        for (int y = 0; y < img.height(); ++y) {
            if (qGray(img.pixel(img.width() / 2 + 3, y)) < 250) {
                top = qMin(top, y);
                bottom = y;
            }
        }
        check247(bottom - top > 0.5 * canvas.width(),
                 at + QStringLiteral("pie of %1 px on a canvas of %2").arg(bottom - top).arg(canvas.width()));

        g->placeLegendAnchorWidenPage(Graph::LegendTopRight);
        pump247(120);
        check247(g->height() == layer.height() && (smallPage || g->legend()->numColumns() <= columns)
                         && g->legend()->rect().width() <= g->plotWidget()->canvas()->width(),
                 at + QStringLiteral("back above the pie: %1 columns, were %2")
                              .arg(g->legend()->numColumns()).arg(columns));
    }
}

// 247j (R14-labday-2, R14-guiday-1, -2): the peak analyzer with a constant baseline
void peakAnalyzer247(ApplicationWindow *w)
{
    // Three Gauss peaks on a background that rises by 0.2 per degree, and a small fourth one
    const double centers[4] = { 38.45, 44.7, 65.1, 74.0 };
    const double heights[4] = { 800.0, 400.0, 250.0, 50.0 };
    const double fwhm[4] = { 0.28, 0.35, 0.47, 0.5 };
    const int n = 1200;
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("S247P")), n, 2);
    for (int r = 0; r < n; ++r) {
        const double x = 20.0 + 0.05 * r;
        double y = 30.0 + 0.2 * x + 2.0 * std::sin(12.9898 * r * r);
        for (int k = 0; k < 4; ++k)
            y += heights[k] * std::exp(-4.0 * M_LN2 * std::pow((x - centers[k]) / fwhm[k], 2));
        t->setCell(r, 0, x);
        t->setCell(r, 1, y);
    }
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!g) {
        check247(false, "247j: graph");
        return;
    }
    MultiPeakFit fit(w, g, MultiPeakFit::Gauss, 4);
    check247(fit.setDataFromCurve(g->curve(0)->title().text(), g), "247j: data");
    fit.setBaselineMode(MultiPeakFit::BaselineConstant);
    fit.setNumPeaks(4);
    fit.autoDetectPeaks(4);
    fit.fit();
    const std::vector<double> res = fit.results();
    PlotCurve *base = fit.insertBaselineCurve();
    check247(base && std::fabs(base->y(0) - res.back()) < 1e-6 * res.back()
                     && std::fabs(base->y(0) - 40.0) < 4.0,
             QStringLiteral("247j: baseline drawn at %1, fitted %2").arg(base ? base->y(0) : 0.0)
                     .arg(res.back()));
    Table *areas = fit.integratePeaksToTable();
    for (int k = 0; areas && k < 4; ++k) {
        const double want = heights[k] * fwhm[k] * std::sqrt(M_PI / (4.0 * M_LN2));
        const double got = areas->column(4)->valueAt(k);
        // the constant lies 5 counts too low under the last peak, which is 50 counts high
        check247(std::fabs(areas->column(1)->valueAt(k) - centers[k]) < 0.15
                         && std::fabs(got - want) < (k == 3 ? 0.5 : 0.1) * want,
                 QStringLiteral("247j: peak at %1 with the area %2, not %3")
                         .arg(areas->column(1)->valueAt(k)).arg(got).arg(want));
    }
    check247(areas, "247j: table of the areas");
}
} // namespace

int runSuite247ReviewFigures(ApplicationWindow *mw)
{
    g247Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win247 win(lang);
        const int before = g247Failures;
        pieLegend247(win.w);
        stackedArea247(win.w);
        leftOut247(win.w);
        clone247(win.w);
        bars3D247(win.w);
        pieLegendOutside247(win.w);
        repeatedNormality247(win.w);
        oldHistograms247(win.w);
        copiedHistograms247(win.w);
        peakAnalyzer247(win.w);
        if (g247Failures > before)
            std::cerr << "  (language " << lang.toStdString() << ")" << std::endl;
    }
    if (g247Failures == 0)
        std::cout << "[PASS] Suite 247 passed.\n";
    return g247Failures == 0 ? 0 : 1;
}

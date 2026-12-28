/***************************************************************************
    File                 : ole_test_suites_231.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 231: colour maps, presets and tick labels.
                           One lettered block per fixed defect (231a, 231b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FirstRunGuide.h"
#include "future/matrix/future_Matrix.h"
#include "Graph3D.h"
#include "GraphInspectorDock.h"
#include "ImageMarker.h"
#include "LayoutLint.h"
#include "LineProfileTool.h"
#include "Plot3DDialog.h"
#include "Spectrogram.h"
#include "SurfaceDialog.h"

#include <QGroupBox>
#include <QTemporaryDir>

namespace {
int g231Failures = 0;

void check231(bool ok, const char *what)
{
    if (ok)
        return;
    ++g231Failures;
    std::cerr << "Suite 231 FAIL: " << what << std::endl;
}

void pump231(int ms = 60)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

double rightMax231(Graph *g)
{
    const QwtScaleDiv *sd = g->plotWidget()->axisScaleDiv(QwtPlot::yRight);
    return qMax(sd->lowerBound(), sd->upperBound());
}

Table *table231(ApplicationWindow *w)
{
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("Data231")), 5, 3);
    for (int r = 0; r < 5; ++r) {
        t->setCell(r, 0, r + 1);
        t->setCell(r, 1, 2 * r + 1); // 1..9
        t->setCell(r, 2, 100 + 25 * r); // 100..200
    }
    return t;
}

//! \a item: text of the object to select in the object tree first (may be empty)
QCheckBox *inspectorCheck231(ApplicationWindow *w, MultiLayer *ml, const char *text,
                             const QString &item = QString())
{
    GraphInspectorDock *dock = w->graphInspectorDock();
    if (!dock)
        return nullptr;
    dock->show();
    dock->setCollapsedRail(false);
    dock->setTargetMultiLayer(ml, true);
    dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
    pump231();
    for (QTreeWidget *tree : dock->findChildren<QTreeWidget *>()) {
        const auto hits = item.isEmpty() ? QList<QTreeWidgetItem *>()
                                         : tree->findItems(item, Qt::MatchContains | Qt::MatchRecursive);
        if (!hits.isEmpty()) {
            tree->setCurrentItem(hits.first());
            emit tree->itemClicked(hits.first(), 0);
            pump231();
            break;
        }
    }
    for (QCheckBox *cb : dock->findChildren<QCheckBox *>()) {
        if (cb->text() == GraphInspectorDock::tr(text) && cb->isVisibleTo(dock))
            return cb;
    }
    return nullptr;
}

// 231a: the axis of a colour bar has the Z scale, so a curve cannot be moved to it.
void curveToColorBarAxis231(ApplicationWindow *w)
{
    Table *t = table231(w);
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Scatter);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    DataCurve *mapped = g ? dynamic_cast<DataCurve *>(g->curve(1)) : nullptr;
    check231(mapped != nullptr, "231a: setup");
    if (!mapped)
        return;
    w->activateSubWindow(ml);
    DataCurve::PointColorMap pcm;
    pcm.enabled = true;
    pcm.zColumn = t->colName(2);
    pcm.showColorBar = true;
    mapped->setPointColorMap(pcm);
    g->syncPointColorBar();
    check231(g->hasColorScaleOnAxis(QwtPlot::yRight) && std::fabs(rightMax231(g) - 200.0) < 1e-6,
             "231a: colour bar");

    g->setCurveAxes(0, QwtPlot::xBottom, QwtPlot::yRight);
    check231(g->curve(0)->yAxis() == QwtPlot::yLeft && std::fabs(rightMax231(g) - 200.0) < 1e-6,
             "231a: a curve was moved to the axis of the colour bar");

    QCheckBox *rightY = inspectorCheck231(w, ml, "Plot on Right-Y");
    check231(rightY && !rightY->isChecked(), "231a: inspector check box");
    if (rightY) {
        rightY->click();
        pump231();
        check231(!rightY->isChecked() && g->curve(0)->yAxis() == QwtPlot::yLeft
                         && g->curve(1)->yAxis() == QwtPlot::yLeft
                         && std::fabs(rightMax231(g) - 200.0) < 1e-6,
                 "231a: the inspector moved a curve to the axis of the colour bar");
    }

    // Without the colour bar the right axis is free again.
    pcm.showColorBar = false;
    mapped->setPointColorMap(pcm);
    g->syncPointColorBar();
    g->setCurveAxes(0, QwtPlot::xBottom, QwtPlot::yRight);
    check231(g->curve(0)->yAxis() == QwtPlot::yRight, "231a: right axis without a colour bar");
    // ... and the colour bar does not take it back from the curve.
    pcm.showColorBar = true;
    mapped->setPointColorMap(pcm);
    g->syncPointColorBar();
    check231(!g->hasColorScaleOnAxis(QwtPlot::yRight) && rightMax231(g) < 20.0,
             "231a: the colour bar rescaled the axis of a curve");
}

// 231b: the colour bar of a heatmap is not shown on an axis that a curve uses.
void colorBarOnCurveAxis231(ApplicationWindow *w)
{
    Table *t = table231(w);
    Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("Mat231")), 5, 5);
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 5; ++c)
            m->setCell(r, c, 100.0 + r * 5 + c);
    MultiLayer *ml = w->plotSpectrogram(m, Graph::ColorMap);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    auto *sp = g ? dynamic_cast<Spectrogram *>(g->plotItem(0)) : nullptr;
    check231(sp != nullptr, "231b: setup");
    if (!sp)
        return;
    w->activateSubWindow(ml);
    sp->showColorScale(QwtPlot::yRight, false);
    g->insertCurve(t, t->colName(1), Graph::Line);
    const int ci = g->curves() - 1;
    g->setCurveAxes(ci, QwtPlot::xBottom, QwtPlot::yRight);
    g->enableAxis(QwtPlot::yRight, true);
    g->setScale(QwtPlot::yRight, 0, 10);
    check231(g->plotItem(ci)->yAxis() == QwtPlot::yRight, "231b: curve on the right axis");

    QCheckBox *bar = inspectorCheck231(w, ml, "Show Colorbar", m->name());
    check231(bar && !bar->isChecked(), "231b: inspector check box");
    if (bar) {
        bar->click();
        pump231();
        check231(!bar->isChecked() && !sp->hasColorScale() && std::fabs(rightMax231(g) - 10) < 1e-6,
                 "231b: the inspector showed the colour bar on the axis of a curve");
        sp->showColorScale(QwtPlot::yRight, false); // each path is checked on its own
        g->enableAxis(QwtPlot::yRight, true);
        g->setScale(QwtPlot::yRight, 0, 10);
    }

    QPointer<PlotDialog> pd = new PlotDialog(true, w);
    pd->setAttribute(Qt::WA_DeleteOnClose);
    pd->setMultiLayer(ml);
    pd->show();
    pump231();
    QTreeWidget *tree = pd->findChild<QTreeWidget *>();
    QTreeWidgetItem *page = tree ? tree->topLevelItem(0) : nullptr;
    QTreeWidgetItem *layer = page && page->childCount() > 0 ? page->child(0) : nullptr;
    if (layer && layer->childCount() > 0) {
        layer->setExpanded(true);
        tree->setCurrentItem(layer->child(0));
        pump231();
    }
    QGroupBox *box = nullptr;
    for (QGroupBox *b : pd->findChildren<QGroupBox *>()) {
        if (b->title() == PlotDialog::tr("Color Bar Scale"))
            box = b;
    }
    check231(box && !box->isChecked(), "231b: group box of the dialog");
    if (box) {
        box->setChecked(true);
        for (QPushButton *b : pd->findChildren<QPushButton *>()) {
            if (b->text() == PlotDialog::tr("&Apply") || b->text() == PlotDialog::tr("Apply"))
                b->click();
        }
        pump231(450);
        check231(!box->isChecked() && !sp->hasColorScale() && std::fabs(rightMax231(g) - 10) < 1e-6,
                 "231b: the dialog showed the colour bar on the axis of a curve");
        sp->showColorScale(QwtPlot::yRight, false); // each path is checked on its own
        g->enableAxis(QwtPlot::yRight, true);
        g->setScale(QwtPlot::yRight, 0, 10);
    }
    if (pd)
        pd->close();
    pump231();

    // Hiding and showing the heatmap does not bring the colour bar back over the curve either.
    // (the axis is given to the curve while the heatmap with its colour bar is hidden).
    g->setCurveAxes(ci, QwtPlot::xBottom, QwtPlot::yLeft);
    sp->showColorScale(QwtPlot::yRight, true);
    g->showCurve(0, false);
    g->setCurveAxes(ci, QwtPlot::xBottom, QwtPlot::yRight);
    g->setScale(QwtPlot::yRight, 0, 10);
    check231(g->plotItem(ci)->yAxis() == QwtPlot::yRight, "231b: hidden heatmap keeps the axis");
    g->showCurve(0, true);
    check231(!sp->hasColorScale() && std::fabs(rightMax231(g) - 10) < 1e-6,
             "231b: showing the heatmap again rescaled the axis of a curve");
}
Graph3D *surface231(ApplicationWindow *w, double x0, double step, double z0, double dz)
{
    Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("Mat231")), 5, 5);
    m->setCoordinates(x0, x0 + 4 * step, x0, x0 + 4 * step);
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 5; ++c)
            m->setCell(r, c, z0 + dz * (r + c));
    auto *g = new Graph3D(QString(), &w->d_workspace, nullptr);
    g->setAttribute(Qt::WA_DeleteOnClose);
    g->addMatrixData(m);
    g->setFilledMesh();
    w->customPlot3D(g);
    g->resize(520, 420);
    g->setName(w->generateUniqueName(QStringLiteral("Graph3D")));
    w->initPlot3D(g);
    pump231();
    return g;
}

QStringList axisLimits231(Graph3D *g, int axis)
{
    return g->scaleLimits().mid(5 * axis, 5);
}

// 231c: 3D plots: limits, zoom and colours.
void graph3D231(ApplicationWindow *w)
{
    // A limit keeps all of its digits on the way through the dialogs.
    Graph3D *g = surface231(w, 1234567.25, 0.5, 100.0, 1.0);
    check231(axisLimits231(g, 0).value(0).toDouble() == 1234567.25
                     && axisLimits231(g, 0).value(1).toDouble() == 1234569.25,
             "231c: scaleLimits() rounded a limit");
    auto *pd = new Plot3DDialog(w);
    pd->setScales(g->scaleLimits());
    const QStringList opts = pd->scaleOptions(0, 1234567.25, 1234569.25, QStringLiteral("5"),
                                              QStringLiteral("5"));
    check231(opts.value(0).toDouble() == 1234567.25 && opts.value(1).toDouble() == 1234569.25,
             "231c: scaleOptions() rounded a limit");
    delete pd;
    auto *sd = new SurfaceDialog(w);
    sd->setLimits(1234567.25, 1234569.25, -1e-9, 1.0 / 3.0, 0.0, 1e12);
    QList<double> shown;
    for (QLineEdit *e : sd->findChildren<QLineEdit *>())
        shown << e->text().toDouble();
    check231(shown.contains(1234567.25) && shown.contains(1234569.25) && shown.contains(1.0 / 3.0),
             "231c: SurfaceDialog rounded a limit");
    delete sd;

    // The zoom of the dialog is relative to the whole box, whatever the size of the data.
    for (double size : { 1e-15, 1.0, 12.0, 20.0, 1e6 }) {
        Graph3D *z = surface231(w, 0.0, size / 4, 0.0, size / 8);
        for (double zoom : { 0.5, 1.0, 5.0 }) {
            z->updateZoom(zoom);
            check231(std::fabs(z->zoom() - zoom) < 1e-6 * zoom, "231c: zoom of the dialog");
        }
        z->setAttribute(Qt::WA_DeleteOnClose);
        z->askOnCloseEvent(false);
        z->close();
    }

    // With a Z range the colours run over the Z axis, as the colour bar shows.
    Graph3D *c = surface231(w, 0.0, 1.0, 100.0, 1.0); // Z 100..108
    QStringList limits = axisLimits231(c, 2);
    limits[0] = QStringLiteral("0");
    limits[1] = QStringLiteral("1000");
    c->updateScale(2, limits);
    const Qwt3D::Color *map = c->sp->dataColor();
    const Qwt3D::RGBA low = (*map)(0, 0, 0.0), data = (*map)(0, 0, 108.0), top = (*map)(0, 0, 1000.0);
    check231(std::fabs(data.r - low.r) + std::fabs(data.g - low.g) + std::fabs(data.b - low.b)
                     < 0.5 * (std::fabs(top.r - low.r) + std::fabs(top.g - low.g)
                              + std::fabs(top.b - low.b)),
             "231c: 108 of 0..1000 has the colour of the top of the colour bar");

    // An X range wider than the matrix adds no values.
    limits = axisLimits231(g, 0);
    limits[0] = QStringLiteral("1234560");
    limits[1] = QStringLiteral("1234580");
    g->updateScale(0, limits);
    check231(g->zStart() == 100.0 && g->zStop() == 108.0 && g->sp->hull().minVertex.z >= 100.0,
             "231c: cells outside the matrix were given the value 0");
}
//! Repeatable random numbers 0..1
double random231()
{
    static quint32 state = 1;
    state = state * 1664525u + 1013904223u;
    return double(state >> 8) / double(1u << 24);
}

QVector<double> ranges231(Graph *g)
{
    QVector<double> out;
    for (int axis : { int(QwtPlot::xBottom), int(QwtPlot::yLeft) }) {
        const QwtScaleDiv *sd = g->plotWidget()->axisScaleDiv(axis);
        out << sd->lowerBound() << sd->upperBound();
    }
    return out;
}

// 231d: an automatic scale fits the data after they became much smaller or larger, too: it is
// the scale of a new graph of the same data.
void autoscaleAfterChange231(ApplicationWindow *w)
{
    const auto fill = [](Table *t, double fx, double fy, double y0) {
        for (int r = 0; r < 21; ++r) {
            const double x = 0.5 * r;
            t->setCell(r, 0, fx * x);
            t->setCell(r, 1, fy * (y0 + 10 * x + 3 * std::sin(x)));
        }
    };
    const auto plot = [w](Table *t, int style) -> Graph * {
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, style);
        pump231(20);
        return ml ? ml->activeGraph() : nullptr;
    };
    const QList<QPair<double, double>> factors = { { 1.0, 1e-3 },   { 1.0, 1e-9 }, { 1.0, 1e-15 },
                                                   { 1e-9, 1e-9 }, { 1e3, 1e6 } };
    for (int style : { int(Graph::Scatter), int(Graph::LineSymbols) }) {
        for (bool log : { false, true }) {
            for (const auto &f : factors) {
                // 1e3, 1e6: y no longer begins near zero, so zero does not belong to the axis
                const double y0 = (f.second > 1.0) ? 200.0 : 0.0;
                Table *t = w->newTable(w->generateUniqueName(QStringLiteral("Data231")), 21, 2);
                fill(t, 1.0, 1.0, 0.0);
                Graph *g = plot(t, style);
                Table *t2 = w->newTable(w->generateUniqueName(QStringLiteral("Data231")), 21, 2);
                fill(t2, f.first, f.second, y0);
                Graph *fresh = plot(t2, style);
                check231(g && fresh, "231d: setup");
                if (!g || !fresh)
                    return;
                if (log) {
                    for (Graph *gr : { g, fresh }) {
                        gr->setScale(QwtPlot::yLeft, 1.0, 10.0, 0.0, 5, 8, 1);
                        gr->setAutoScale();
                    }
                }
                fill(t, f.first, f.second, y0);
                w->updateCurves(t, t->colName(0));
                w->updateCurves(t, t->colName(1));
                pump231(20);
                const QVector<double> a = ranges231(g), b = ranges231(fresh);
                bool same = true;
                for (int i = 0; i < a.size(); ++i)
                    same = same && std::fabs(a[i] - b[i]) <= 1e-6 * std::fabs(b[i]);
                if (!same) {
                    std::cerr << "  factors " << f.first << " " << f.second << " log " << log << ": "
                              << a[0] << ".." << a[1] << ", " << a[2] << ".." << a[3] << " new graph "
                              << b[0] << ".." << b[1] << ", " << b[2] << ".." << b[3] << std::endl;
                }
                check231(same, "231d: the scale depends on the earlier data");
                check231(log || a[3] <= 1.5 * f.second * (y0 + 98.4), "231d: the scale does not fit");
                for (Graph *gr : { g, fresh }) {
                    MultiLayer *ml = gr->multiLayerParent();
                    ml->askOnCloseEvent(false);
                    ml->close();
                }
            }
        }
    }
}

// Masking the points far outside keeps the automatic scale on a round number: they are still
// shown and belong to the range, so they decide as well whether it begins at zero.
void autoscaleWithMask231(ApplicationWindow *w)
{
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("Data231")), 20, 2);
    for (int r = 0; r < 20; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r < 17 ? 6.4 + 5 * r : 1e8);
    }
    for (int i = 0; i < 2; ++i) { // a graph from before the mask, a new one
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check231(g != nullptr, "231d: setup of the mask");
        if (!g)
            return;
        t->column(1)->setMasked(Interval<int>(17, 19), true);
        w->updateCurves(t, t->colName(1));
        pump231(20);
        const QVector<double> a = ranges231(g);
        std::cout << "[INFO] 231d: masked " << a[2] << ".." << a[3] << "\n";
        check231(a[2] == 0.0 && a[3] >= 1e8, "231d: the scale does not begin at zero");
        ml->askOnCloseEvent(false);
        ml->close();
    }
}

// 231e: the search for a free place for the legend stays quick with very many points, and does
// not overlook a narrow peak.
void legendOfManyCurves231(ApplicationWindow *w)
{
    const int rows = 5000, curves = 240;
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("Data231")), 3, 2);
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check231(g != nullptr, "231e: setup");
    if (!g)
        return;
    QVector<double> x(rows), y(rows);
    const auto addCurves = [&](bool noise) {
        while (g->curves() > 1)
            g->removeCurve(1);
        for (int c = 0; c < curves; ++c) {
            for (int r = 0; r < rows; ++r) {
                x[r] = r;
                // peaks of one point in the right half, at the height of the legend
                y[r] = noise ? random231() : ((r > 2600 && r % 501 == c) ? 0.95 : 0.1);
            }
            auto *pc = new PlotCurve(QStringLiteral("c%1").arg(c));
            pc->setData(x.constData(), y.constData(), rows);
            pc->setStyle(QwtPlotCurve::Lines);
            g->insertPlotItem(pc, Graph::Line);
        }
        g->setScale(QwtPlot::xBottom, 0, rows);
        g->setScale(QwtPlot::yLeft, 0, 1);
        if (!g->legend())
            g->newLegend();
        g->legend()->setText(QStringLiteral("\\c{2}one line"));
    };
    addCurves(true);
    QElapsedTimer timer;
    timer.start();
    g->placeLegendAnchor(Graph::LegendAutoAvoidData);
    const qint64 ms = timer.elapsed();
    std::cout << "[INFO] 231e: legend placed in " << ms << " ms\n";
    check231(ms < 4000, "231e: placing the legend takes seconds");

    addCurves(false);
    g->placeLegendAnchor(Graph::LegendAutoAvoidData);
    const QRect leg = g->legend()->rect();
    const double half = g->plotWidget()->canvasMap(QwtPlot::xBottom).xTransform(2600.0);
    const double base = g->plotWidget()->canvasMap(QwtPlot::yLeft).xTransform(0.1);
    if (leg.right() > half && leg.top() < base)
        std::cerr << "  legend " << leg.left() << ".." << leg.right() << ", peaks from " << half
                  << std::endl;
    check231(leg.right() <= half || leg.top() >= base, "231e: the legend lies on the peaks");
    ml->askOnCloseEvent(false);
    ml->close();
}

// 231f: a line through many unsorted points is drawn in a moment, and looks as before.
void tangledLine231()
{
    QVector<double> x(150000), y(150000);
    for (int i = 0; i < x.size(); ++i) {
        x[i] = random231() + random231() + random231() - 1.5;
        y[i] = random231() + random231() + random231() - 1.5;
    }
    const auto draw = [&x, &y](int n, const QColor &color, double zoom, bool reference, qint64 *ms) {
        const QRect canvas(10, 10, 460, 380);
        QwtScaleMap xMap, yMap;
        xMap.setScaleInterval(-1.6 / zoom, 1.6 / zoom);
        xMap.setPaintInterval(canvas.left(), canvas.right());
        yMap.setScaleInterval(-1.6 / zoom, 1.6 / zoom);
        yMap.setPaintInterval(canvas.bottom(), canvas.top());
        QImage img(480, 400, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::white);
        QPainter p(&img);
        p.setClipRect(canvas);
        const QPen pen(color, 1.5);
        if (reference) {
            QPolygonF poly;
            for (int i = 0; i < n; ++i)
                poly << QPointF(xMap.xTransform(x[i]), yMap.xTransform(y[i]));
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(pen);
            p.drawPolyline(poly);
        } else {
            PlotCurve c(QStringLiteral("tangle"));
            c.setData(x.constData(), y.constData(), n);
            c.setStyle(QwtPlotCurve::Lines);
            c.setRenderHint(QwtPlotItem::RenderAntialiased, true);
            c.setPen(pen);
            QElapsedTimer timer;
            timer.start();
            c.draw(&p, xMap, yMap, canvas);
            if (ms)
                *ms = timer.elapsed();
        }
        p.end();
        return img;
    };
    for (double zoom : { 1.0, 3.0 }) {
        qint64 ms = 0;
        draw(150000, Qt::blue, zoom, false, &ms);
        std::cout << "[INFO] 231f: 150000 points, zoom " << zoom << ": " << ms << " ms\n";
        check231(ms < 4000, "231f: drawing an unsorted line takes seconds");
    }
    // The picture is the one of the plain polyline, for a transparent pen as well.
    for (const QColor &color : { QColor(0, 0, 160), QColor(0, 0, 160, 100) }) {
        for (double zoom : { 1.0, 3.0 }) {
            const QImage a = draw(30000, color, zoom, false, nullptr);
            const QImage b = draw(30000, color, zoom, true, nullptr);
            int differ = 0, painted = 0;
            for (int py = 0; py < a.height(); ++py) {
                for (int px = 0; px < a.width(); ++px) {
                    const int va = qRed(a.pixel(px, py)), vb = qRed(b.pixel(px, py));
                    painted += (vb < 250);
                    differ += (std::abs(va - vb) > 60);
                }
            }
            std::cout << "[INFO] 231f: " << differ << " of " << painted << " pixels differ\n";
            check231(painted > 20000 && differ < painted / 50, "231f: the line looks different");
        }
    }
}

// 231g: in a low window (1366x768 at 125 %) a new graph keeps a page on which its text fits, and
// the buttons of the tips can be reached.
void lowWorkspace231(ApplicationWindow *w)
{
    w->setUiStyleByName(QStringLiteral("origin"), false);
    w->resize(1097, 569);
    pump231(200);
    MultiLayer *ml = CurveMathTools::loadSampleDataset(w, QStringLiteral("intro_simple_xy"), true);
    pump231(300);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check231(g && g->legend(), "231g: setup");
    if (!g || !g->legend())
        return;
    const QSizeF page = ml->currentPageSize();
    const LayoutLint::Report rep = LayoutLint::check(ml);
    std::cout << "[INFO] 231g: workspace " << w->d_workspace.viewport()->height() << " px, page "
              << page.width() << " x " << page.height() << " zoom " << ml->pageZoom() << ", "
              << rep.problems.size() << " problems\n";
    for (const QString &line : rep.logLines())
        std::cout << "[INFO] 231g: " << line.toStdString() << "\n";
    for (const LayoutLint::Problem &p : rep.problems) {
        check231(p.kind != LayoutLint::ProblemKind::OutsidePage
                         && p.kind != LayoutLint::ProblemKind::Clipped,
                 "231g: text of a new graph is cut off");
    }
    check231(ml->width() <= w->d_workspace.viewport()->width()
                     && ml->height() <= w->d_workspace.viewport()->height(),
             "231g: the graph window is larger than the workspace");

    ToriFirstRunGuide::resetSessionState();
    QWidget *card = ToriFirstRunGuide::showOn(ml);
    pump231();
    auto *close = card ? card->findChild<QPushButton *>(QStringLiteral("firstRunGuideClose")) : nullptr;
    check231(close != nullptr, "231g: tips");
    if (close) {
        const QPoint corner = close->mapTo(ml, close->rect().bottomRight());
        check231(ml->contentsRect().contains(corner), "231g: the Close button is out of reach");
        close->click();
        pump231();
    }
    w->resize(1280, 900);
    pump231();
}
//! Gives the test access to the contour lines that Spectrogram draws.
class SpectrogramProbe231 : public Spectrogram
{
public:
    explicit SpectrogramProbe231(Matrix *m) : Spectrogram(m) { }
    using Spectrogram::renderContourLines;
};

bool descending231(Graph *g, int axis)
{
    const QwtScaleDiv *sd = g->plotWidget()->axisScaleDiv(axis);
    return sd->lowerBound() > sd->upperBound();
}

bool inverted231(Graph *g, int axis)
{
    return g->plotWidget()->axisScaleEngine(axis)->testAttribute(QwtScaleEngine::Inverted);
}

// 231h: a heatmap of a matrix whose rows run downwards has an inverted axis, also when the colour
// bar takes the left axis; the colour bar itself always runs upwards.
void descendingMatrix231(ApplicationWindow *w)
{
    Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("Mat231")), 4, 6);
    m->setCoordinates(0, 10, 6, 0);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 6; ++c)
            m->setCell(r, c, 6 * r + c);
    MultiLayer *ml = w->plotSpectrogram(m, Graph::ColorMap);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    auto *sp = g ? dynamic_cast<Spectrogram *>(g->plotItem(0)) : nullptr;
    check231(sp != nullptr, "231h: setup");
    if (!sp)
        return;
    check231(descending231(g, QwtPlot::yLeft) && inverted231(g, QwtPlot::yLeft)
                     && !inverted231(g, QwtPlot::xBottom),
             "231h: the y axis is not marked as inverted");
    sp->showColorScale(QwtPlot::yLeft, true);
    g->replot();
    check231(sp->yAxis() == QwtPlot::yRight && descending231(g, QwtPlot::yRight)
                     && inverted231(g, QwtPlot::yRight),
             "231h: the y axis lost its direction on the right side");
    check231(!descending231(g, QwtPlot::yLeft) && !inverted231(g, QwtPlot::yLeft),
             "231h: the colour bar on the left runs downwards");
    sp->showColorScale(QwtPlot::yRight, true);
    g->replot();
    check231(sp->yAxis() == QwtPlot::yLeft && descending231(g, QwtPlot::yLeft)
                     && inverted231(g, QwtPlot::yLeft) && !descending231(g, QwtPlot::yRight)
                     && !inverted231(g, QwtPlot::yRight),
             "231h: the axes after moving the colour bar back");
    ml->askOnCloseEvent(false);
    ml->close();
}

// 231i: contour lines reach the last row and column of the matrix.
void contourLinesToTheEdge231(ApplicationWindow *w)
{
    for (int n : { 5, 10 }) {
        Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("Mat231")), n, n);
        m->setCoordinates(0, 1, 0, 1);
        for (int r = 0; r < n; ++r)
            for (int c = 0; c < n; ++c)
                m->setCell(r, c, double(r + c) / (n - 1)); // z = x + y
        SpectrogramProbe231 sp(m);
        sp.setLevelsNumber(4); // 0.5, 1, 1.5
        for (const QSize &raster : { QSize(4 * n, 4 * n), QSize(1, 1) }) {
            const QPolygonF line =
                    sp.renderContourLines(QwtDoubleRect(0, 0, 1, 1), raster).value(1.5);
            const QRectF box = line.boundingRect();
            check231(std::fabs(box.left() - 0.5) < 1e-9 && std::fabs(box.top() - 0.5) < 1e-9
                             && std::fabs(box.right() - 1) < 1e-9
                             && std::fabs(box.bottom() - 1) < 1e-9,
                     "231i: a contour line stops before the edge of the data");
        }
    }
}

// 231j: the pixel line profile begins with the first pixel and averages without rounding;
// 231k: the intensity matrix has the pixels of the image in the graph, with or without its file.
void imageTools231(ApplicationWindow *w)
{
    QImage img(40, 20, QImage::Format_RGB32);
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const int v = 100 + 3 * x + y % 2;
            img.setPixel(x, y, qRgb(v, v, v));
        }
    QTemporaryDir dir;
    MultiLayer *ml = w->newGraph(w->generateUniqueName(QStringLiteral("Image231")));
    Graph *g = ml ? ml->activeGraph() : nullptr;
    ImageMarker *mrk = g ? g->addImage(img, dir.filePath(QStringLiteral("moved.png"))) : nullptr;
    check231(mrk != nullptr, "231j: setup");
    if (!mrk)
        return;
    const long key = g->imageMarkerKeys().last();

    const auto profile = [&](const QPoint &from, const QPoint &to, int average) {
        QVector<QVector<double>> rows;
        g->setSelectedMarker(key);
        LineProfileTool tool(g, average);
        QObject::connect(&tool, &LineProfileTool::createTablePlot,
                         [&rows](const QString &, const QString &, QList<Column *> cols) {
                             for (int r = 0; r < cols.first()->rowCount(); ++r) {
                                 QVector<double> row;
                                 for (Column *c : cols)
                                     row << c->valueAt(r);
                                 rows << row;
                             }
                             qDeleteAll(cols);
                         });
        const QPoint o = mrk->rect().topLeft();
        check231(tool.calculateLineProfile(o + from, o + to), "231j: no profile");
        return rows;
    };
    check231(mrk->size() == img.size(), "231j: the image is not shown at its size");
    const auto across = profile({ 0, 10 }, { 39, 10 }, 1);
    check231(across.size() == 40 && across.first() == QVector<double>({ 0, 0, 10, 100 })
                     && across.last() == QVector<double>({ 39, 39, 10, 217 }),
             "231j: horizontal profile");
    const auto up = profile({ 7, 19 }, { 5, 2 }, 1);
    check231(up.size() == 18 && up.first() == QVector<double>({ 0, 7, 19, 122 })
                     && up.last() == QVector<double>({ 17, 5, 2, 115 }),
             "231j: vertical profile");
    check231(profile({ 3, 4 }, { 3, 4 }, 1).size() == 1, "231j: profile of one pixel");
    const auto mean = profile({ 0, 10 }, { 39, 10 }, 3); // rows 9, 10, 11: +1, +0, +1
    check231(!mean.isEmpty() && std::fabs(mean.first().last() - (100 + 2.0 / 3)) < 1e-9,
             "231j: the average is cut off to a whole number");

    const auto matrices = [w]() {
        QList<Matrix *> out;
        for (MyWidget *win : w->windowsList())
            if (Matrix *m = qobject_cast<Matrix *>(win))
                out << m;
        return out;
    };
    const QList<Matrix *> before = matrices();
    g->setSelectedMarker(key);
    g->showIntensityTable();
    Matrix *made = nullptr;
    for (Matrix *m : matrices())
        if (!before.contains(m))
            made = m;
    check231(made && made->numRows() == 20 && made->numCols() == 40 && made->cell(0, 0) == 101
                     && made->cell(19, 39) == 217,
             "231k: no matrix of an image whose file was moved");
    ml->askOnCloseEvent(false);
    ml->close();
}

// 231l: with a logarithmic colour scale the inspector shows and sets the Z range in data units.
void logColorRange231(ApplicationWindow *w)
{
    Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("Mat231")), 4, 4);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            m->setCell(r, c, std::pow(10.0, (4 * r + c) / 5.0)); // 1..1000
    MultiLayer *ml = w->plotSpectrogram(m, Graph::ColorMap);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    auto *sp = g ? dynamic_cast<Spectrogram *>(g->plotItem(0)) : nullptr;
    check231(sp != nullptr, "231l: setup");
    if (!sp)
        return;
    w->activateSubWindow(ml);
    sp->setLogColorScale(true);
    g->replot();
    QCheckBox *custom = inspectorCheck231(w, ml, "Custom Z Range", m->name());
    check231(custom && !custom->isChecked(), "231l: inspector check box");
    if (custom) {
        custom->click();
        pump231();
        const QwtScaleDiv *bar = g->plotWidget()->axisScaleDiv(QwtPlot::yRight);
        check231(sp->hasCustomValueRange() && std::fabs(bar->lowerBound() - 1) < 1e-9
                         && std::fabs(bar->upperBound() - 1000) < 1e-6,
                 "231l: ticking the box changed the colour range");
        check231(sp->customZMin() == 1 && sp->customZMax() == 1000, "231l: limits of the box");
    }
    ml->askOnCloseEvent(false);
    ml->close();
}

// 231m: numbers without tabs are pasted into a matrix cell by cell, as into a worksheet.
void matrixPasteText231()
{
    const auto cells = [](const char *text) {
        QStringList rows;
        for (const QStringList &row : future::Matrix::splitPastedText(QString::fromUtf8(text)))
            rows << row.join(QLatin1Char('|'));
        return rows.join(QLatin1Char('/'));
    };
    const QList<QPair<const char *, const char *>> cases = {
        { "1\t2\n3\t4", "1|2/3|4" },
        { "1 2\n3 4", "1|2/3|4" },
        { "  1.5   -2e3\r\n\r\n10    4", "1.5|-2e3//10|4" },
        { "1.5,2.5\n3.5,4.5", "1.5|2.5/3.5|4.5" },
        { "1;2;3\n4;5;6", "1|2|3/4|5|6" },
        // one number, and texts, stay one cell
        { "0,5\n1,25", "0,5/1,25" },
        { "1,234\n5,678", "1,234/5,678" },
        { "not a number\n5", "not a number/5" },
        { "1 2\tx y", "1 2|x y" },
    };
    for (const auto &c : cases) {
        const QString got = cells(c.first);
        if (got != QLatin1String(c.second))
            std::cerr << "  " << c.first << " -> " << got.toStdString() << std::endl;
        check231(got == QLatin1String(c.second), "231m: pasted text is split wrongly");
    }
}
} // namespace

int runSuite231ReviewColorMaps(ApplicationWindow *mw)
{
    g231Failures = 0;
    if (!mw)
        return 1;

    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        auto *w = new ApplicationWindow();
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1280, 900);
        w->show();
        pump231();
        curveToColorBarAxis231(w);
        colorBarOnCurveAxis231(w);
        graph3D231(w);
        autoscaleAfterChange231(w);
        autoscaleWithMask231(w);
        descendingMatrix231(w);
        contourLinesToTheEdge231(w);
        imageTools231(w);
        logColorRange231(w);
        matrixPasteText231();
        lowWorkspace231(w);
        if (lang == QLatin1String("en"))
            legendOfManyCurves231(w);
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    tangledLine231();

    if (g231Failures == 0)
        std::cout << "[PASS] Suite 231 passed.\n";
    return g231Failures == 0 ? 0 : 1;
}

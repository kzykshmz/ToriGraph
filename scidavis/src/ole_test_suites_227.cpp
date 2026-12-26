/***************************************************************************
    File                 : ole_test_suites_227.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 227: graph rendering, layout and export.
                           One lettered block per fixed defect (227a, 227b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ExpDecayDialog.h"
#include "IntDialog.h"
#include "RangeSelectorTool.h"

#include <gsl/gsl_statistics.h>

namespace {
int g227Failures = 0;

void check227(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g227Failures;
    std::cerr << "Suite 227 FAIL: " << what.toStdString() << std::endl;
}

Table *table227(ApplicationWindow *mw, const QString &name, const QVector<double> &x,
                const QVector<double> &y)
{
    Table *t = mw->newTable(name, x.size(), 2);
    for (int r = 0; r < x.size(); ++r) {
        t->setCell(r, 0, x[r]);
        t->setCell(r, 1, y[r]);
    }
    return t;
}

void close227(MyWidget *w)
{
    if (!w)
        return;
    w->askOnCloseEvent(false);
    w->close();
}

//! Legends that list curves (free text markers are not counted).
QStringList curveLegends227(Graph *g)
{
    QStringList found;
    for (int key : g->textMarkerKeys()) {
        Legend *leg = g->textMarker(key);
        if (leg && leg->text().contains(QStringLiteral("\\c{")))
            found << leg->text();
    }
    return found;
}

// 227a: a box / whisker / notch bound <= 0 on a log axis must not drop the rest of the box
void testBoxOnLogAxis227(ApplicationWindow *mw)
{
    QVector<double> x, y;
    for (int i = 0; i < 20; ++i) {
        x << i + 1;
        y << std::exp(i / 3.0);
    }
    Table *t = table227(mw, QStringLiteral("S227Box"), x, y);
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Box);
    BoxCurve *bc = ml ? dynamic_cast<BoxCurve *>(ml->activeGraph()->curve(0)) : nullptr;
    check227(bc != nullptr, "227a: box plot created");
    if (!bc)
        return;

    const double q25 = gsl_stats_quantile_from_sorted_data(y.constData(), 1, y.size(), 0.25);
    const double q50 = gsl_stats_median_from_sorted_data(y.constData(), 1, y.size());
    const double q75 = gsl_stats_quantile_from_sorted_data(y.constData(), 1, y.size(), 0.75);
    const double mean = gsl_stats_mean(y.constData(), 1, y.size());
    const double sd = gsl_stats_sd(y.constData(), 1, y.size());
    check227(q50 - 1.57 * (q75 - q25) / std::sqrt(20.0) < 0.0 && mean - sd < 0.0,
             "227a: the data must have a lower notch bound and mean - SD below 0");

    QwtScaleMap xMap, yMap;
    xMap.setScaleInterval(bc->x(0) - 1.0, bc->x(0) + 1.0);
    xMap.setPaintInterval(0, 200);
    yMap.setTransformation(new QwtScaleTransformation(QwtScaleTransformation::Log10));
    yMap.setScaleInterval(0.5, 1000.0);
    yMap.setPaintInterval(600, 0);
    auto render = [&]() {
        QImage img(200, 601, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        static_cast<QwtPlotItem *>(bc)->draw(&p, xMap, yMap, QRect(0, 0, 200, 601));
        return img;
    };
    auto isFill = [&](const QImage &img, int px, double v) {
        return img.pixelColor(px, yMap.transform(v)) == QColor(Qt::red);
    };
    auto hasInk = [&](const QImage &img, int px, double v) {
        for (int d = -1; d <= 1; ++d) // the pen may land on a neighbouring row / column
            if (img.pixelColor(px, yMap.transform(v) + d) != QColor(Qt::white)
                || img.pixelColor(px + d, yMap.transform(v)) != QColor(Qt::white))
                return true;
        return false;
    };

    bc->setBrush(QBrush(Qt::red));
    bc->setPen(QPen(Qt::black, 1.0));
    bc->setBoxStyle(BoxCurve::Notch);
    bc->setBoxRange(BoxCurve::r25_75, 75.0);
    bc->setWhiskersRange(BoxCurve::Tukey15IQR, 1.5);
    const QImage notch = render();
    check227(isFill(notch, 70, q25 * 1.1), "227a: notched box is filled just above Q1");
    check227(isFill(notch, 70, q75 / 1.1), "227a: notched box is filled just below Q3");
    check227(!isFill(notch, 70, q50), "227a: the notch cuts in at the median");
    check227(!isFill(notch, 70, q25 / 1.2) && !isFill(notch, 70, q75 * 1.2),
             "227a: nothing is filled outside the notched box");

    bc->setBoxStyle(BoxCurve::Rect);
    bc->setWhiskersRange(BoxCurve::SD, 1.0);
    const QImage sdWhisker = render();
    check227(hasInk(sdWhisker, 92, mean + sd), "227a: the upper SD whisker keeps its cap");
    check227(hasInk(sdWhisker, 100, 1.0), "227a: the lower SD whisker runs down to the axis end");
    check227(isFill(sdWhisker, 70, q25 * 1.1), "227a: the box beside SD whiskers is drawn");

    bc->setWhiskersRange(BoxCurve::None, 0.0);
    bc->setBoxRange(BoxCurve::SD, 1.0);
    const QImage sdBox = render();
    check227(isFill(sdBox, 70, 100.0) && isFill(sdBox, 70, 1.0),
             "227a: a mean +/- SD box is drawn from the axis end up to mean + SD");
    check227(!isFill(sdBox, 70, (mean + sd) * 1.2), "227a: the SD box ends at mean + SD");
    close227(ml);
    close227(t);
}

// 227b: Pareto and Q-Q plots carry one legend that lists both curves
void testOneLegend227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Legend"), { 1, 2, 3, 4, 5, 6 },
                        { 15, 80, 35, 50, 20, 42 });
    for (int kind = 0; kind < 2; ++kind) {
        const QString what = kind == 0 ? QStringLiteral("Pareto") : QStringLiteral("Q-Q");
        t->deselectAll();
        t->setCellsSelected(0, 1, 5, 1, true);
        mw->activateSubWindow(t);
        if (kind == 0)
            mw->plotPareto();
        else
            mw->plotQQ();
        MultiLayer *ml = qobject_cast<MultiLayer *>(mw->windowsList().last());
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check227(g && g->curves() == 2, "227b: " + what + " plot has two curves");
        if (!g)
            continue;
        const QStringList legends = curveLegends227(g);
        check227(legends.size() == 1,
                 QStringLiteral("227b: %1 plot has %2 legends").arg(what).arg(legends.size()));
        check227(!legends.isEmpty() && legends.first().contains(QLatin1String("\\c{1}"))
                         && legends.first().contains(QLatin1String("\\c{2}")),
                 "227b: the " + what + " legend lists both curves");
        close227(ml);
    }
}

} // namespace

int runSuite227ReviewGraphRender(ApplicationWindow *mw)
{
    g227Failures = 0;
    if (!mw)
        return 1;

    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", true);
    testBoxOnLogAxis227(mw);
    testOneLegend227(mw);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);

    if (g227Failures == 0)
        std::cout << "[PASS] Suite 227 passed.\n";
    return g227Failures == 0 ? 0 : 1;
}

/***************************************************************************
    File                 : ole_test_suites_247.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 247: drawing, scales and export of figures (review round 11).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "Graph3D.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "Table.h"

#include <QElapsedTimer>
#include <QStatusBar>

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
        if (g247Failures > before)
            std::cerr << "  (language " << lang.toStdString() << ")" << std::endl;
    }
    if (g247Failures == 0)
        std::cout << "[PASS] Suite 247 passed.\n";
    return g247Failures == 0 ? 0 : 1;
}

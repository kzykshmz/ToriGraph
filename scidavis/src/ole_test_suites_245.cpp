/***************************************************************************
    File                 : ole_test_suites_245.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 245: page size, page zoom, automatic layout and linked axes.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PythonAutomationServer.h"
#include "ScaleDraw.h"
#include "Table.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTimer>

#include <cmath>
#include <functional>

namespace {
int g245Failures = 0;

void check245(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g245Failures;
    std::cerr << "Suite 245 FAIL: " << what.toStdString() << std::endl;
}

void pump245(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win245
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win245(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump245();
    }
    ~Win245()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
    ApplicationWindow *operator->() const { return w; }
};

Table *table245(ApplicationWindow *w, const QString &name, const QVector<qreal> &x,
                const QVector<qreal> &y)
{
    Table *t = w->newTable(name, x.size(), 2);
    t->setColName(0, "X");
    t->setColName(1, "Y");
    t->setColPlotDesignation(0, SciDAVis::X);
    t->column(0)->replaceValues(0, x);
    t->column(1)->replaceValues(0, y);
    return t;
}

MultiLayer *plot245(ApplicationWindow *w, Table *t)
{
    MultiLayer *ml = w->multilayerPlot(t, QStringList{ t->name() + "_Y" }, Graph::Scatter);
    pump245();
    return ml;
}

QString text245(const QRect &r)
{
    return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}

// 245a: a layout made on a page shown smaller gives the same figure as at 100 %. The commands for
// the page itself do so on a magnified page, too; the layouts after an edit use its extra pixels.
void layoutAtZoom245(ApplicationWindow *w)
{
    const QVector<QPair<QString, std::function<void(MultiLayer *)>>> commands = {
        { "arrange", [](MultiLayer *ml) { ml->arrangeLayers(false, false); } },
        { "fit layers", [](MultiLayer *ml) { ml->fitLayersToPage(); } },
        { "fill page", [](MultiLayer *ml) { ml->fillPageWithFrames(); } },
        { "frame size", [](MultiLayer *ml) { ml->setFrameSizeMm(QSizeF(60, 60)); } },
        { "page size", [](MultiLayer *ml) { ml->setPageSizePhysical(120, 90, MultiLayer::UnitMm, 300); } },
        { "fit page", [](MultiLayer *ml) { ml->fitPageToLayers(); } },
        { "title", [](MultiLayer *ml) { ml->layer(1)->setTitle("Title of the graph"); } },
        { "numbers", [](MultiLayer *ml) {
             Graph *g = ml->layer(1);
             QFont f = g->axisFont(QwtPlot::xBottom);
             f.setPointSize(f.pointSize() + 8);
             g->setAxisFont(QwtPlot::xBottom, f);
         } },
    };
    Table *t = table245(w, "Zoom245", { 0, 1, 2, 3 }, { 0, 1, 4, 9 });
    const QStringList pageCommands = { "fill page", "frame size", "fit page" };
    for (const auto &command : commands) {
        QString wanted;
        for (const double zoom : { 1.0, 0.25, 0.5, 2.0 }) {
            if (zoom > 1.0 && !pageCommands.contains(command.first))
                continue;
            MultiLayer *ml = plot245(w, t);
            ml->setPageSizePhysical(170, 120, MultiLayer::UnitMm, 300);
            ml->setPageZoom(zoom);
            command.second(ml);
            pump245();
            check245(qAbs(ml->pageZoom() - zoom) < 1e-9, "a: the zoom changes with " + command.first);
            ml->setPageZoom(1.0);
            const QString figure = text245(MultiLayer::layerFrameRect(ml->layer(1))) + " on "
                    + text245(ml->canvasWidget()->rect());
            if (zoom == 1.0)
                wanted = figure;
            check245(figure == wanted,
                     QStringLiteral("a: %1 at zoom %2: frame %3, at 100 %: %4")
                             .arg(command.first).arg(zoom).arg(figure, wanted));
            ml->askOnCloseEvent(false);
            ml->close();
        }
    }
}

// 245b: a project opened in the window keeps the size and the layout of its px pages
void openedPage245(const QString &lang)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("page245.sciprj");
    QRect saved;
    {
        Win245 win(lang); // headless, as the SDK makes such files
        MultiLayer *ml = plot245(win.w, table245(win.w, "Page245", { 0, 1, 2 }, { 0, 1, 4 }));
        ml->setPageSizePhysical(640, 640, MultiLayer::UnitPx, 300);
        ml->canvasWidget()->resize(640, 640);
        ml->fitLayersToPage();
        pump245();
        check245(ml->currentPageSize() == QSizeF(640, 640), "b: the page to save");
        saved = MultiLayer::layerFrameRect(ml->layer(1));
        win->saveFolder(win->projectFolder(), path);
    }
    for (const QSize &screen : { QSize(1600, 1000), QSize(1100, 600) }) {
        Win245 host(lang);
        host->projectname = QStringLiteral("host245.sciprj"); // keeps this window open
        host->setHeadlessMode(false);
        ApplicationWindow *opened = host->openProject(path);
        check245(opened, "b: open");
        if (!opened)
            return;
        opened->setAttribute(Qt::WA_DontShowOnScreen, true);
        opened->resize(screen);
        opened->show();
        pump245(300);
        MultiLayer *ml = nullptr;
        for (MyWidget *w : opened->windowsList())
            if (auto *m = qobject_cast<MultiLayer *>(w))
                ml = m;
        const auto check = [&](const QString &when) {
            const QSizeF page = ml->currentPageSize();
            const double zoom = ml->pageZoom();
            const QRect f = MultiLayer::layerFrameRect(ml->layer(1));
            const QString what = QStringLiteral(" %1 in a window of %2 x %3")
                                         .arg(when).arg(screen.width()).arg(screen.height());
            check245(page == QSizeF(640, 640),
                     QStringLiteral("b: page %1 x %2").arg(page.width()).arg(page.height()) + what);
            check245(qAbs(f.x() / zoom - saved.x()) <= 2 && qAbs(f.y() / zoom - saved.y()) <= 2
                             && qAbs(f.width() / zoom - saved.width()) <= 2
                             && qAbs(f.height() / zoom - saved.height()) <= 2,
                     QStringLiteral("b: frame %1 at zoom %2, saved %3")
                                     .arg(text245(f)).arg(zoom).arg(text245(saved)) + what);
        };
        check245(ml && ml->isVisible(), "b: the graph is shown");
        if (ml && ml->isVisible()) {
            check("after opening");
            check245(!opened->isWindowModified(), "b: opening changed the project");
            ml->showNormal();
            pump245(200);
            check("as a normal window");
            opened->resize(1000, 520); // a lower workspace moves the graph windows into it
            pump245(200);
            check("after the main window was made smaller");

            // the SDK asks for a size that the window has no room for
            PythonAutomationServer server(opened);
            server.handleRpcRequest(
                    { { "jsonrpc", "2.0" },
                      { "id", 1 },
                      { "method", "graph.set_page_size" },
                      { "params", QJsonObject{ { "graph", ml->name() }, { "width", 700 },
                                               { "height", 610 }, { "unit", "px" } } } });
            pump245(200);
            check245(ml->currentPageSize() == QSizeF(700, 610),
                     QStringLiteral("b: page %1 x %2 instead of 700 x 610")
                             .arg(ml->currentPageSize().width())
                             .arg(ml->currentPageSize().height()));
        }
        opened->savedProject();
        opened->setOleEmbeddedMode(true);
        delete opened;
    }
}

// 245c: the preset manager opens with its whole form visible where the screen has the room
void presetManager245(ApplicationWindow *w)
{
    plot245(w, table245(w, "Preset245", { 0, 1, 2 }, { 0, 1, 4 }));
    bool seen = false;
    QTimer closer;
    closer.setInterval(100);
    QObject::connect(&closer, &QTimer::timeout, [&]() {
        auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg)
            return;
        QScrollArea *form = nullptr;
        for (QScrollArea *a : dlg->findChildren<QScrollArea *>())
            if (a->widget() && a->widget()->findChild<QComboBox *>())
                form = a;
        if (form && !seen) {
            seen = true;
            const int hidden = form->horizontalScrollBar()->maximum();
            const bool room = dlg->width() < dlg->screen()->availableGeometry().width() * 0.85;
            check245(hidden == 0 || !room,
                     QStringLiteral("c: %1 px of the form are hidden at the right, dialog %2 px wide")
                             .arg(hidden).arg(dlg->width()));
        }
        dlg->reject();
    });
    closer.start();
    qApp->setProperty("torigraph_noninteractive", false);
    w->setHeadlessMode(false);
    w->showStylePresetManagerDialog();
    w->setHeadlessMode(true);
    qApp->setProperty("torigraph_noninteractive", true);
    check245(seen, "c: the preset manager opens");
}

//! Places (0 .. 1 from left to right) of values on an axis.
double place245(Graph *g, int axis, double value)
{
    const QwtScaleMap map = g->plotWidget()->canvasMap(axis);
    return (map.xTransform(value) - map.p1()) / (map.p2() - map.p1());
}

QString ticks245(Graph *g, int axis)
{
    QStringList out;
    for (double v : g->plotWidget()->axisScaleDiv(axis)->ticks(QwtScaleDiv::MajorTick))
        out << QString::number(v);
    return out.join(' ');
}

// 245d: a linked layer has the break of its parent
void linkedBreak245(ApplicationWindow *w)
{
    Table *t = table245(w, "Break245", { 0, 10, 20, 80, 90, 100 }, { 1, 2, 3, 4, 5, 6 });
    struct Case
    {
        QString formula;
        std::function<double(double)> f;
        bool log;
    };
    const QVector<Case> cases = {
        { "x", [](double x) { return x; }, false },
        { "x/1000", [](double x) { return x / 1000; }, false },
        { "300-2*x", [](double x) { return 300 - 2 * x; }, false },
        { "1000/x", [](double x) { return 1000 / x; }, false },
        { "x", [](double x) { return x; }, true },
        { "x/1000", [](double x) { return x / 1000; }, true },
    };
    for (const Case &c : cases) {
        for (const bool breakFirst : { true, false }) {
            MultiLayer *ml = plot245(w, t);
            Graph *g = ml->layer(1);
            const double lo = c.log ? 1.0 : 0.0;
            g->setScale(QwtPlot::xBottom, lo, 100.0, 0.0, 5, 1, c.log ? 1 : 0);
            Graph::AxisBreakSpec brk;
            brk.enabled = true;
            brk.breakFrom = 25.0;
            brk.breakTo = 75.0;
            brk.positionPct = 0.4;
            brk.log10Before = brk.log10After = c.log;
            if (breakFirst)
                g->setAxisBreak(QwtPlot::xBottom, brk);
            Graph *child = ml->addLinkedLayer(g, true, false, c.formula);
            if (!breakFirst)
                g->setAxisBreak(QwtPlot::xBottom, brk);
            pump245();
            const QString what = QStringLiteral("d: %1%2, %3: ").arg(c.formula, c.log ? " (log)" : "",
                                                                     breakFirst ? "break first" : "layer first");
            for (const double x : { 10.0, 20.0, 80.0, 90.0 }) {
                for (int axis : { QwtPlot::xBottom, QwtPlot::xTop }) {
                    const double wanted = place245(g, QwtPlot::xBottom, x);
                    const double got = place245(child, axis, c.f(x));
                    check245(qAbs(got - wanted) < 0.006,
                             what + QStringLiteral("x = %1 at %2 instead of %3").arg(x).arg(got).arg(wanted));
                }
            }
            const double cut1 = qMin(c.f(25.0), c.f(75.0)), cut2 = qMax(c.f(25.0), c.f(75.0));
            int ticks = 0;
            for (double v : child->plotWidget()->axisScaleDiv(QwtPlot::xTop)->ticks(QwtScaleDiv::MajorTick)) {
                ++ticks;
                check245(v <= cut1 || v >= cut2, what + "number in the break: " + QString::number(v));
            }
            check245(ticks >= 2, what + "ticks " + ticks245(child, QwtPlot::xTop));
            auto *draw = dynamic_cast<ScaleDraw *>(child->plotWidget()->axisScaleDraw(QwtPlot::xTop));
            check245(draw && draw->hasAxisBreakIndicator(), what + "no break mark");
            g->clearAxisBreak(QwtPlot::xBottom);
            pump245();
            check245(qAbs(place245(child, QwtPlot::xTop, c.f(50.0)) - place245(g, QwtPlot::xBottom, 50.0)) < 0.006
                             && draw && !draw->hasAxisBreakIndicator()
                             && !child->axisBreak(QwtPlot::xBottom).enabled,
                     what + "the break stays after the parent's was removed");
            ml->askOnCloseEvent(false);
            ml->close();
        }
    }
}

// 245e: a formula without a value at an end of the parent's axis
void partlyDefinedFormula245(ApplicationWindow *w)
{
    Table *t = table245(w, "Formula245", { 0, 10, 20, 80, 90, 100 }, { 1, 2, 3, 4, 5, 6 });
    struct Case
    {
        QString formula;
        std::function<double(double)> f;
        double from; //!< the formula has a value above it
    };
    const QVector<Case> cases = {
        { "log10(x)", [](double x) { return std::log10(x); }, 0 },
        { "ln(x)+3", [](double x) { return std::log(x) + 3; }, 0 },
        { "sqrt(x-5)", [](double x) { return std::sqrt(x - 5); }, 5 },
        { "sqrt(x-50)", [](double x) { return std::sqrt(x - 50); }, 50 },
    };
    for (const Case &c : cases) {
        MultiLayer *ml = plot245(w, t);
        Graph *g = ml->layer(1);
        g->setScale(QwtPlot::xBottom, 0.0, 100.0, 0.0, 5, 1);
        Graph *child = ml->addLinkedLayer(g, true, false, c.formula);
        pump245();
        for (const double x : { 60.0, 80.0, 100.0 })
            check245(qAbs(place245(child, QwtPlot::xTop, c.f(x)) - x / 100) < 0.006,
                     QStringLiteral("e: %1 of %2 at %3").arg(c.formula).arg(x)
                             .arg(place245(child, QwtPlot::xTop, c.f(x))));
        int shown = 0;
        for (double v : child->plotWidget()->axisScaleDiv(QwtPlot::xTop)->ticks(QwtScaleDiv::MajorTick)) {
            const double at = place245(child, QwtPlot::xTop, v);
            ++shown;
            check245(at >= c.from / 100 - 0.006 && at <= 1.001 && qAbs(c.f(100 * at) - v) < 0.03,
                     QStringLiteral("e: %1: %2 at %3").arg(c.formula).arg(v).arg(at));
        }
        check245(shown >= 2, "e: " + c.formula + ": ticks " + ticks245(child, QwtPlot::xTop));
    }
    MultiLayer *ml = plot245(w, t);
    Graph *none = ml->addLinkedLayer(ml->layer(1), true, false, "sqrt(-1-x*x)");
    check245(ticks245(none, QwtPlot::xTop).isEmpty(),
             "e: numbers of a formula without a value: " + ticks245(none, QwtPlot::xTop));
}

// 245f: the frame lines at the top and right follow new data also after their step was set
void oppositeAxes245(ApplicationWindow *w)
{
    Table *t = table245(w, "Follow245", { 1, 20, 50, 90, 100 }, { 1, 2, 3, 4, 5 });
    MultiLayer *ml = plot245(w, t);
    Graph *g = ml->layer(1);
    const auto range = [g](int axis) {
        const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(axis);
        return QStringLiteral("%1 .. %2").arg(d->lowerBound()).arg(d->upperBound());
    };
    const QList<QPair<int, int>> pairs = { { QwtPlot::xTop, QwtPlot::xBottom },
                                           { QwtPlot::yRight, QwtPlot::yLeft } };
    for (const auto &p : pairs) { // as auto_layout does for fewer numbers
        g->enableAxis(p.first, true);
        const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(p.second);
        const double lo = d->lowerBound(), hi = d->upperBound();
        g->setScale(p.first, lo, hi, (hi - lo) / 2, 5, 1);
    }
    t->column(0)->replaceValues(0, { 1, 40, 120, 200, 330 });
    t->column(1)->replaceValues(0, { 1, 20, 30, 40, 50 });
    pump245();
    for (const auto &p : pairs)
        check245(range(p.first) == range(p.second),
                 QStringLiteral("f: axis %1 shows %2, the opposite one %3")
                         .arg(p.first).arg(range(p.first), range(p.second)));
    // a range of its own stays
    g->setScale(QwtPlot::xTop, 0, 7);
    g->setAxisRangeUserFixed(QwtPlot::xTop, true);
    t->column(0)->replaceValues(0, { 1, 4, 5, 6, 9 });
    pump245();
    check245(range(QwtPlot::xTop) == "0 .. 7", "f: a range of its own: " + range(QwtPlot::xTop));
}
} // namespace

int runSuite245ReviewPageAndLinks(ApplicationWindow *mw)
{
    g245Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        {
            Win245 win(lang);
            layoutAtZoom245(win.w);
            presetManager245(win.w);
            linkedBreak245(win.w);
            partlyDefinedFormula245(win.w);
            oppositeAxes245(win.w);
        }
        openedPage245(lang);
    }
    if (g245Failures == 0)
        std::cout << "[PASS] Suite 245 passed.\n";
    return g245Failures == 0 ? 0 : 1;
}

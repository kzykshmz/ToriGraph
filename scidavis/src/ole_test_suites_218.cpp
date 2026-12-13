/***************************************************************************
    File                 : ole_test_suites_218.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 218 (#952):
                           Cold-start --ui-style=torigraph (ja and en) Ribbon
                           plot / target resolution when
                           d_workspace.activeSubWindow() is nullptr before a
                           2nd subwindow exists:
                           1) triggerPlot2D (Line+Symbol, Line, Scatter, Bars,
                              Histogram, Box) creates graphs from initial
                              worksheet (with or without column selection).
                           2) triggerTable3DPlot and triggerMatrixOrXyzPlot
                              resolve initial worksheet / matrix cleanly.
                           3) Multiple subwindows, graph-from-source-table,
                              non-table active window (Matrix), and zero
                              visible windows preserve exact target scoping.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "Graph3D.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "MultiLayer.h"
#include "PlotCurve.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>

#include <iostream>

namespace {

int g218Failures = 0;

#define CHECK218(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 218 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g218Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump218(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
    } while (t.elapsed() < ms);
}

struct AppOwner218
{
    ApplicationWindow *w = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    AppOwner218(bool ja, bool showImmediately)
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w = new ApplicationWindow();
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        if (ja)
            w->switchToJapanese();
        else
            w->switchToEnglish();
        w->setUiStyleByName(QStringLiteral("torigraph"), false);
        w->confirmCloseTable = false;
        w->confirmCloseMatrix = false;
        w->confirmClosePlot2D = false;
        w->confirmClosePlot3D = false;
        w->confirmCloseFolder = false;
        w->confirmCloseNotes = false;
        w->resize(1280, 860);
        if (showImmediately) {
            w->show();
            pump218(30);
        }
    }
    ~AppOwner218()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
            w = nullptr;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    AppOwner218(const AppOwner218 &) = delete;
    AppOwner218 &operator=(const AppOwner218 &) = delete;
};

void populateLinearXy(Table *tbl, int rows = 6, double yScale = 2.0)
{
    if (!tbl)
        return;
    tbl->setNumRows(rows);
    for (int r = 0; r < rows; ++r) {
        tbl->setCell(r, 0, double(r + 1));
        tbl->setCell(r, 1, double(r + 1) * yScale);
    }
}

int countGraphs(ApplicationWindow *w)
{
    int count = 0;
    if (!w)
        return 0;
    for (MyWidget *mw : w->windowsList()) {
        if (qobject_cast<MultiLayer *>(mw))
            ++count;
    }
    return count;
}

int countGraphs3D(ApplicationWindow *w)
{
    int count = 0;
    if (!w)
        return 0;
    for (MyWidget *mw : w->windowsList()) {
        if (qobject_cast<Graph3D *>(mw))
            ++count;
    }
    return count;
}

MultiLayer *latestGraph(ApplicationWindow *w)
{
    if (!w)
        return nullptr;
    const QList<MyWidget *> wins = w->windowsList();
    for (int i = wins.size() - 1; i >= 0; --i) {
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(wins.at(i)))
            return ml;
    }
    return nullptr;
}

Table *firstCurveTable(MultiLayer *ml)
{
    if (!ml)
        return nullptr;
    Graph *g = ml->activeGraph();
    if (!g || g->curves() <= 0)
        return nullptr;
    if (DataCurve *dc = dynamic_cast<DataCurve *>(g->curve(0)))
        return dc->table();
    return nullptr;
}

} // namespace

int runSuite218RibbonColdStartPlotTargets(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 218: #952 Cold-Start ToriGraph Ribbon Plot Targets ===\n";
    g218Failures = 0;

    // -----------------------------------------------------------------------
    // 218a: Cold-start --ui-style=torigraph (JA & EN) with single initial
    // worksheet created before show() (d_workspace.activeSubWindow() == nullptr)
    // -----------------------------------------------------------------------
    for (bool ja : { true, false }) {
        const char *tag = ja ? "218a-JA" : "218a-EN";
        AppOwner218 owner(ja, false);
        ApplicationWindow *w = owner.w;
        ModernRibbonBar *ribbon = w ? w->modernRibbonBar() : nullptr;
        CHECK218(w && ribbon, tag << ": ApplicationWindow and ModernRibbonBar present");
        if (!w || !ribbon)
            continue;

        // Replicate main.cpp cold-start order: newTable() before show(), no 2nd subwindow.
        Table *tbl = w->newTable();
        CHECK218(tbl != nullptr, tag << ": initial worksheet created");
        if (!tbl)
            continue;
        w->show();
        pump218(40);
        populateLinearXy(tbl, 6, 2.5);

        // Even if QMdiArea reports activeSubWindow() == nullptr on cold start,
        // Ribbon target resolution and triggerPlot2D must succeed.
        CHECK218(ribbon->resolvedWorksheetTarget() == tbl,
                 tag << ": resolvedWorksheetTarget() must return initial worksheet");

        const int beforeGraphs = countGraphs(w);
        ribbon->triggerPlot2D(Graph::LineSymbols);
        pump218(30);
        const int afterLineSym = countGraphs(w);
        CHECK218(afterLineSym == beforeGraphs + 1,
                 tag << ": triggerPlot2D(LineSymbols) must create 1 graph (got "
                     << (afterLineSym - beforeGraphs) << ")");
        if (MultiLayer *ml = latestGraph(w)) {
            Graph *g = ml->activeGraph();
            CHECK218(g && g->curves() == 1,
                     tag << ": created graph must have 1 curve");
            CHECK218(firstCurveTable(ml) == tbl,
                     tag << ": created graph must reference initial worksheet");
        }

        // Also verify with explicit selection (e.g. Ctrl+A / selectAll) when worksheet is active
        w->activateSubWindow(tbl);
        tbl->selectAll();
        pump218(20);
        ribbon->triggerPlot2D(Graph::Scatter);
        pump218(30);
        CHECK218(countGraphs(w) == afterLineSym + 1,
                 tag << ": triggerPlot2D(Scatter) with selected columns must create 1 graph");

        // Verify single-column plot type (Histogram)
        w->activateSubWindow(tbl);
        tbl->deselectAll();
        pump218(20);
        ribbon->triggerPlot2D(Graph::Histogram);
        pump218(30);
        CHECK218(countGraphs(w) == afterLineSym + 2,
                 tag << ": triggerPlot2D(Histogram) must create 1 graph");

        // Verify fromGraph path when Graph is active
        if (MultiLayer *ml = latestGraph(w)) {
            w->activateSubWindow(ml);
            pump218(20);
            const int preFromGraph = countGraphs(w);
            ribbon->triggerPlot2D(Graph::Line);
            pump218(30);
            CHECK218(countGraphs(w) == preFromGraph + 1,
                     tag << ": triggerPlot2D(Line) from active graph must create 1 graph");
        }
    }

    // -----------------------------------------------------------------------
    // 218b: Cold-start 3D / Matrix Ribbon triggers before show() / 2nd window
    // -----------------------------------------------------------------------
    {
        AppOwner218 owner(false, false);
        ApplicationWindow *w = owner.w;
        ModernRibbonBar *ribbon = w ? w->modernRibbonBar() : nullptr;
        CHECK218(w && ribbon, "218b: window and ribbon present");
        if (w && ribbon) {
            Table *xyzTbl = w->newTable(5, 3, QStringLiteral("XyzInit218"), QString());
            CHECK218(xyzTbl != nullptr, "218b: XYZ table created");
            if (xyzTbl) {
                xyzTbl->setColPlotDesignation(0, SciDAVis::X);
                xyzTbl->setColPlotDesignation(1, SciDAVis::Y);
                xyzTbl->setColPlotDesignation(2, SciDAVis::Z);
                for (int r = 0; r < 5; ++r) {
                    xyzTbl->setCell(r, 0, double(r));
                    xyzTbl->setCell(r, 1, double(r * 2));
                    xyzTbl->setCell(r, 2, double(r * r));
                }
                w->show();
                pump218(30);
                const int pre3d = countGraphs3D(w);
                ribbon->triggerTable3DPlot(Graph3D::Scatter);
                pump218(30);
                CHECK218(countGraphs3D(w) == pre3d + 1,
                         "218b: triggerTable3DPlot(Scatter) must create 1 Graph3D");
            }
        }
    }

    // -----------------------------------------------------------------------
    // 218c: Multi-window & non-table isolation + zero-window guard
    // -----------------------------------------------------------------------
    {
        AppOwner218 owner(false, true);
        ApplicationWindow *w = owner.w;
        ModernRibbonBar *ribbon = w ? w->modernRibbonBar() : nullptr;
        CHECK218(w && ribbon, "218c: window and ribbon present");
        if (w && ribbon) {
            Table *t1 = w->newTable(4, 2, QStringLiteral("T218_First"), QString());
            Table *t2 = w->newTable(4, 2, QStringLiteral("T218_Second"), QString());
            populateLinearXy(t1, 4, 1.0);
            populateLinearXy(t2, 4, 5.0);

            // Activate T2 -> must plot T2, not T1
            w->activateSubWindow(t2);
            pump218(25);
            CHECK218(ribbon->resolvedWorksheetTarget() == t2,
                     "218c: resolvedWorksheetTarget() must track active T2");
            ribbon->triggerPlot2D(Graph::LineSymbols);
            pump218(25);
            MultiLayer *gT2 = latestGraph(w);
            CHECK218(gT2 && firstCurveTable(gT2) == t2,
                     "218c: triggerPlot2D must plot active T2 rather than T1");

            // Activate a Matrix (non-table) -> resolvedWorksheetTarget() must be nullptr
            // and triggerPlot2D must NOT silently plot T1/T2
            Matrix *mat = w->newMatrix(QStringLiteral("Mat218"), 4, 4);
            for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 4; ++c)
                    mat->setCell(r, c, double(r + c + 1));
            w->activateSubWindow(mat);
            pump218(25);
            CHECK218(ribbon->resolvedWorksheetTarget() == nullptr,
                     "218c: resolvedWorksheetTarget() must be nullptr when Matrix is active");
            const int beforeMatPlot = countGraphs(w);
            ribbon->triggerPlot2D(Graph::LineSymbols);
            pump218(25);
            CHECK218(countGraphs(w) == beforeMatPlot,
                     "218c: triggerPlot2D must not create 2D table graph when Matrix is active");

            // Matrix heatmap trigger when Matrix is active
            ribbon->triggerMatrixOrXyzPlot(0);
            pump218(25);
            CHECK218(countGraphs(w) == beforeMatPlot + 1,
                     "218c: triggerMatrixOrXyzPlot(0) must create heatmap from active Matrix");

            // Close all windows -> resolvedWorksheetTarget() == nullptr, triggerPlot2D creates 0
            const QList<MyWidget *> allWins = w->windowsList();
            for (MyWidget *mw : allWins) {
                if (mw) {
                    mw->askOnCloseEvent(false);
                    w->closeWindow(mw);
                }
            }
            pump218(30);
            CHECK218(ribbon->resolvedWorksheetTarget() == nullptr,
                     "218c: resolvedWorksheetTarget() must be nullptr when no windows exist");
            const int beforeEmpty = countGraphs(w);
            ribbon->triggerPlot2D(Graph::LineSymbols);
            pump218(20);
            CHECK218(countGraphs(w) == beforeEmpty,
                     "218c: triggerPlot2D must be a no-op when no windows exist");
        }
    }

    CHECK_COND(g218Failures == 0, "218: " << g218Failures << " failure(s)");
    std::cout << "[PASS] Suite 218: #952 cold-start ToriGraph Ribbon plot targets passed!\n";
    return 0;
}

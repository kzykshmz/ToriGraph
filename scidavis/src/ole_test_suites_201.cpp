/***************************************************************************
    File                 : ole_test_suites_201.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 201 (#697 #1-#3):
                           201a: FitDialog CI/PI bands on live Auto Recalc
                                 (NonLinearBuiltIn + Polynomial/Linear) and
                                 .sciprj round-trip with 0 orphaned curves.
                           201b: Full-column DataCurve growth on Table resize /
                                 insertRows + downstream Linear/FitDialog recalc,
                                 while intentional sub-ranges stay fixed.
                           201c: Dependent formula_error cleared on Undo of
                                 column deletion and re-applied on Redo.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FitDialog.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "PlotCurve.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "core/column/Column.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QUndoStack>

#include <cmath>
#include <iostream>

namespace {

int g201Failures = 0;

#define CHECK201(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 201" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g201Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump201(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool near201(double a, double b, double tol = 1e-6)
{
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= tol;
}

struct AppWinGuard201
{
    ApplicationWindow *w = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppWinGuard201(ApplicationWindow *ptr)
        : w(ptr),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (w) {
            w->setHeadlessMode(true);
            w->setAttribute(Qt::WA_DontShowOnScreen, true);
            w->applyUserSettings();
            w->switchToEnglish();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1024, 720);
            w->show();
            pump201(25);
        }
    }
    ~AppWinGuard201()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
            w = nullptr;
        }
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

bool verifyBandOrdering(Graph *g, const QString &srcTitle, const QString &fitTitle)
{
    if (!g)
        return false;
    QwtPlotCurve *cFit = g->curve(fitTitle);
    QwtPlotCurve *cPredHi = g->curve(srcTitle + QStringLiteral("_PredUpper"));
    QwtPlotCurve *cPredLo = g->curve(srcTitle + QStringLiteral("_PredLower"));
    QwtPlotCurve *cConfHi = g->curve(srcTitle + QStringLiteral("_ConfUpper"));
    QwtPlotCurve *cConfLo = g->curve(srcTitle + QStringLiteral("_ConfLower"));
    if (!cFit || !cPredHi || !cPredLo || !cConfHi || !cConfLo)
        return false;
    const int n = cFit->dataSize();
    if (n < 2 || cPredHi->dataSize() != n || cPredLo->dataSize() != n || cConfHi->dataSize() != n
        || cConfLo->dataSize() != n)
        return false;
    for (int i = 0; i < n; ++i) {
        const double pl = cPredLo->y(i);
        const double cl = cConfLo->y(i);
        const double fy = cFit->y(i);
        const double cu = cConfHi->y(i);
        const double pu = cPredHi->y(i);
        if (!std::isfinite(pl) || !std::isfinite(cl) || !std::isfinite(fy) || !std::isfinite(cu)
            || !std::isfinite(pu))
            return false;
        if (!(pl <= cl + 1e-9 && cl <= fy + 1e-9 && fy <= cu + 1e-9 && cu <= pu + 1e-9))
            return false;
    }
    return true;
}

bool runFitDialogModel(ApplicationWindow *app, Graph *g, const QString &modelName,
                       bool confBand, bool predBand, int polyOrder = -1)
{
    FitDialog dlg(app);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.setGraph(g);
    if (!dlg.jumpToModel(modelName)) {
        const QList<QListWidget *> lists = dlg.findChildren<QListWidget *>();
        if (lists.size() < 2)
            return false;
        QListWidget *catList = lists.at(0);
        QListWidget *fnList = lists.at(1);
        catList->setCurrentRow(1); // Built-in
        const QList<QListWidgetItem *> hits = fnList->findItems(modelName, Qt::MatchExactly);
        if (hits.isEmpty())
            return false;
        fnList->setCurrentItem(hits.first());
    }
    if (polyOrder > 0) {
        if (auto *orderSpin = dlg.findChild<QSpinBox *>(QStringLiteral("fitPolynomOrderSpin")))
            orderSpin->setValue(polyOrder);
    }
    dlg.showFitPage();
    if (auto *cbConf = dlg.findChild<QCheckBox *>(QStringLiteral("fitConfBandCheck")))
        cbConf->setChecked(confBand);
    else
        return false;
    if (auto *cbPred = dlg.findChild<QCheckBox *>(QStringLiteral("fitPredBandCheck")))
        cbPred->setChecked(predBand);
    else
        return false;
    if (auto *btnOk = dlg.findChild<QPushButton *>(QStringLiteral("fitConvergeButton")))
        btnOk->click();
    else
        dlg.accept();
    dlg.close();
    pump201(30);
    return true;
}

void run201aFitDialogBandsRecalc()
{
    // 1. Nonlinear FitDialog (ExpDec1) with 95% CI & PI bands -> mutate Y[0]=180 -> .sciprj round-trip
    QTemporaryDir tmpDir;
    CHECK201(tmpDir.isValid(), "a: temp dir");
    const QString prjPath = tmpDir.filePath(QStringLiteral("fit_bands_201.sciprj"));
    QString primaryFitTitle;
    const QString srcTitle = QStringLiteral("TExp_Y");

    {
        AppWinGuard201 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("TExp"), 12, 2);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < 12; ++r) {
            const double x = double(r);
            t->setCell(r, 0, x);
            t->setCell(r, 1, 5.0 + 70.0 * std::exp(-x / 3.0) + ((r % 2 == 0) ? 0.4 : -0.4));
        }

        MultiLayer *ml = w->multilayerPlot(t, QStringList{ srcTitle }, Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK201(g && g->curves() == 1, "a: initial graph");
        if (!g)
            return;

        CHECK201(runFitDialogModel(w.w, g, QStringLiteral("ExpDec1"), true, true),
                 "a: FitDialog ExpDec1 failed");
        CHECK201(g->curves() == 6,
                 "a: expected 6 curves after ExpDec1+CI+PI, got " << g->curves());
        CHECK201(g->shadedBandCount() == 2,
                 "a: expected 2 shaded bands after ExpDec1, got " << g->shadedBandCount());

        RecalcManager *rm = RecalcManager::instance(w.w);
        const QVector<int> ids = rm->linkIds(g);
        CHECK201(ids.size() == 1, "a: expected 1 link on graph, got " << ids.size());
        if (ids.size() == 1) {
            const QVariantMap lp = rm->linkParams(ids.first());
            CHECK201(lp.value(QStringLiteral("confBand")).toBool()
                             && lp.value(QStringLiteral("predBand")).toBool(),
                     "a: link params missing confBand/predBand");
        }
        primaryFitTitle = g->curve(1) ? g->curve(1)->title().text() : QString();
        CHECK201(!primaryFitTitle.isEmpty() && !primaryFitTitle.endsWith(QStringLiteral("_ConfLower")),
                 "a: primary fit title wrong: " << primaryFitTitle.toStdString());
        CHECK201(verifyBandOrdering(g, srcTitle, primaryFitTitle),
                 "a: initial CI/PI band ordering invalid");

        // Trigger live Auto Recalc by mutating Y[0] = 180.0
        QwtPlotCurve *fitBefore = g->curve(primaryFitTitle);
        CHECK201(fitBefore != nullptr, "a: missing primary fit curve before mutation");
        if (fitBefore) {
            const double fitY0Before = fitBefore->y(0);
            t->setCell(0, 1, 180.0);
            pump201(50);

            CHECK201(g->curves() == 6,
                     "a: orphaned curves after live recalc! curves=" << g->curves());
            CHECK201(g->shadedBandCount() == 2,
                     "a: orphaned shaded bands after live recalc! bands=" << g->shadedBandCount());
            QwtPlotCurve *fitAfter = g->curve(primaryFitTitle);
            CHECK201(fitAfter && fitAfter->y(0) > fitY0Before + 50.0,
                     "a: primary fit curve did not update on Y[0]=180.0 (before="
                             << fitY0Before << ", after=" << (fitAfter ? fitAfter->y(0) : -1.0)
                             << ")");
            CHECK201(verifyBandOrdering(g, srcTitle, primaryFitTitle),
                     "a: CI/PI band ordering corrupted after live Auto Recalc");
        }

        CHECK201(w->writeProjectFile(w->projectFolder(), prjPath), "a: writeProjectFile failed");
    }

    // Reload .sciprj and mutate Y[0] again
    {
        AppWinGuard201 wReopen(new ApplicationWindow());
        CHECK201(wReopen->loadProject(prjPath), "a: loadProject failed");
        Table *t = wReopen->table(QStringLiteral("TExp"));
        Graph *g = nullptr;
        for (MyWidget *mw : wReopen->windowsList()) {
            if (auto *ml = qobject_cast<MultiLayer *>(mw)) {
                g = ml->activeGraph();
                if (g)
                    break;
            }
        }
        CHECK201(t && g && g->curves() == 6 && g->shadedBandCount() == 2,
                 "a: reopened project state mismatch (curves=" << (g ? g->curves() : -1)
                                                               << ")");
        if (t && g) {
            const double fitY0Reopen =
                    g->curve(primaryFitTitle) ? g->curve(primaryFitTitle)->y(0) : 0.0;
            t->setCell(0, 1, 250.0);
            pump201(50);
            CHECK201(g->curves() == 6 && g->shadedBandCount() == 2,
                     "a: reopened project orphaned curves/bands on recalc (curves="
                             << g->curves() << ", bands=" << g->shadedBandCount() << ")");
            CHECK201(g->curve(primaryFitTitle)
                             && g->curve(primaryFitTitle)->y(0) > fitY0Reopen + 30.0,
                     "a: reopened primary fit curve did not update on Y[0]=250.0");
            CHECK201(verifyBandOrdering(g, srcTitle, primaryFitTitle),
                     "a: reopened CI/PI band ordering invalid after live recalc");
        }
    }

    // 2. Polynomial (order 1 = Linear, and order 2) via FitDialog with CI/PI bands
    for (int order : { 1, 2 }) {
        AppWinGuard201 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("TPoly"), 10, 2);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < 10; ++r) {
            const double x = double(r + 1);
            t->setCell(r, 0, x);
            t->setCell(r, 1, 2.0 + 3.0 * x + 0.5 * (order == 2 ? x * x : 0.0) + ((r % 2) ? 0.3 : -0.3));
        }
        const QString pSrc = QStringLiteral("TPoly_Y");
        MultiLayer *ml = w->multilayerPlot(t, QStringList{ pSrc }, Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK201(g != nullptr, "a-poly: graph");
        if (!g)
            continue;
        CHECK201(runFitDialogModel(w.w, g, QStringLiteral("Polynomial"), true, true, order),
                 "a-poly: FitDialog Polynomial order=" << order << " failed");
        CHECK201(g->curves() == 6 && g->shadedBandCount() == 2,
                 "a-poly: expected 6 curves & 2 bands, got " << g->curves() << "/"
                                                               << g->shadedBandCount());
        const QString fitName = g->curve(1) ? g->curve(1)->title().text() : QString();
        CHECK201(verifyBandOrdering(g, pSrc, fitName), "a-poly: initial ordering");
        const double yLastBefore = g->curve(fitName) ? g->curve(fitName)->y(g->curve(fitName)->dataSize() - 1) : 0.0;
        t->setCell(9, 1, 200.0);
        pump201(50);
        CHECK201(g->curves() == 6 && g->shadedBandCount() == 2,
                 "a-poly: orphaned curves/bands on recalc (order=" << order << ")");
        CHECK201(g->curve(fitName)
                         && g->curve(fitName)->y(g->curve(fitName)->dataSize() - 1) > yLastBefore + 20.0,
                 "a-poly: fit did not update on recalc (order=" << order << ")");
        CHECK201(verifyBandOrdering(g, pSrc, fitName),
                 "a-poly: band ordering invalid after recalc (order=" << order << ")");
    }
}

void run201bDataCurveFullColumnGrowth()
{
    // 1. Full-column DataCurve grows from 8 -> 10 (setNumRows) -> 12 (insertRows) + FitDialog Linear recalc
    {
        AppWinGuard201 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("T1"), 8, 2);
        t->setColName(0, QStringLiteral("A"));
        t->setColName(1, QStringLiteral("B"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setAutoRecalcFormulas(true);
        for (int r = 0; r < 8; ++r)
            t->setCell(r, 0, double(r + 1));
        t->setCommand(1, QStringLiteral("col(\"A\")*5+10"));
        t->recalculate();
        pump201(30);

        MultiLayer *ml = w->multilayerPlot(t, QStringList{ QStringLiteral("T1_B") },
                                          Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK201(g && g->curves() == 1, "b: initial graph");
        if (!g)
            return;

        auto *dc = dynamic_cast<DataCurve *>(g->curve(0));
        CHECK201(dc && dc->dataSize() == 8 && dc->isFullColumn(),
                 "b: initial DataCurve not 8 pts / fullColumn");

        CHECK201(runFitDialogModel(w.w, g, QStringLiteral("Polynomial"), false, false, 1),
                 "b: FitDialog linear failed");
        CHECK201(g->curves() == 2, "b: expected data + fit curve, got " << g->curves());
        QwtPlotCurve *fitCurve = g->curve(1);
        CHECK201(fitCurve && near201(fitCurve->minXValue(), 1.0)
                         && near201(fitCurve->maxXValue(), 8.0),
                 "b: initial fit range not [1, 8]");

        // Grow table to 10 rows and populate rows 8, 9
        t->setNumRows(10);
        t->setCell(8, 0, 9.0);
        t->setCell(9, 0, 10.0);
        t->recalculate();
        RecalcManager::instance(w.w)->recalculateAll();
        pump201(50);

        CHECK201(near201(t->cell(8, 1), 55.0) && near201(t->cell(9, 1), 60.0),
                 "b: B formula did not expand to 10 rows");
        CHECK201(dc->dataSize() == 10 && dc->endRow() == 9,
                 "b: DataCurve did not expand to 10 points (size=" << dc->dataSize()
                                                                   << ", endRow=" << dc->endRow() << ")");
        CHECK201(near201(dc->x(dc->dataSize() - 1), 10.0)
                         && near201(dc->y(dc->dataSize() - 1), 60.0),
                 "b: DataCurve endpoint did not reach (10, 60): x="
                         << dc->x(dc->dataSize() - 1) << ", y=" << dc->y(dc->dataSize() - 1));
        fitCurve = g->curve(1);
        CHECK201(fitCurve && near201(fitCurve->maxXValue(), 10.0, 1e-4)
                         && near201(fitCurve->maxYValue(), 60.0, 1e-4),
                 "b: downstream Linear Fit did not expand to x=10, y=60: xMax="
                         << (fitCurve ? fitCurve->maxXValue() : -1.0)
                         << ", yMax=" << (fitCurve ? fitCurve->maxYValue() : -1.0));

        // Grow further via insertRows(10, 2)
        t->d_future_table->insertRows(10, 2);
        t->setCell(10, 0, 11.0);
        t->setCell(11, 0, 12.0);
        t->recalculate();
        RecalcManager::instance(w.w)->recalculateAll();
        pump201(50);

        CHECK201(dc->dataSize() == 12 && dc->endRow() == 11,
                 "b: DataCurve did not expand after insertRows (size=" << dc->dataSize()
                                                                       << ", endRow=" << dc->endRow()
                                                                       << ")");
        CHECK201(near201(dc->x(dc->dataSize() - 1), 12.0)
                         && near201(dc->y(dc->dataSize() - 1), 70.0),
                 "b: DataCurve endpoint after insertRows wrong: x="
                         << dc->x(dc->dataSize() - 1) << ", y=" << dc->y(dc->dataSize() - 1));
    }

    // 2. Intentional sub-range curves ([2..5] and [0..4] of 10 rows) MUST NOT expand
    {
        AppWinGuard201 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("TSub"), 10, 2);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 2));
        }

        MultiLayer *ml = w->newGraph(QStringLiteral("GSub"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK201(g != nullptr, "b-sub: graph");
        if (!g)
            return;
        CHECK201(g->insertCurve(t, QStringLiteral("TSub_X"), QStringLiteral("TSub_Y"),
                                Graph::LineSymbols, 2, 5),
                 "b-sub: insert [2..5]");
        CHECK201(g->insertCurve(t, QStringLiteral("TSub_X"), QStringLiteral("TSub_Y"),
                                Graph::LineSymbols, 0, 4),
                 "b-sub: insert [0..4]");
        auto *dcMid = dynamic_cast<DataCurve *>(g->curve(0));
        auto *dcHead = dynamic_cast<DataCurve *>(g->curve(1));
        CHECK201(dcMid && !dcMid->isFullColumn() && dcMid->dataSize() == 4,
                 "b-sub: mid subrange initial");
        CHECK201(dcHead && !dcHead->isFullColumn() && dcHead->dataSize() == 5,
                 "b-sub: head subrange initial");

        t->setNumRows(14);
        for (int r = 10; r < 14; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 2));
        }
        pump201(40);

        CHECK201(dcMid->startRow() == 2 && dcMid->endRow() == 5 && dcMid->dataSize() == 4,
                 "b-sub: [2..5] expanded unexpectedly! size=" << dcMid->dataSize()
                                                               << " endRow=" << dcMid->endRow());
        CHECK201(dcHead->startRow() == 0 && dcHead->endRow() == 4 && dcHead->dataSize() == 5,
                 "b-sub: [0..4] expanded unexpectedly! size=" << dcHead->dataSize()
                                                               << " endRow=" << dcHead->endRow());
    }
}

void run201cUndoColumnDeletionClearsFormulaError()
{
    AppWinGuard201 w(new ApplicationWindow());
    Table *t = w->newTable(QStringLiteral("T3"), 4, 4);
    t->setColName(0, QStringLiteral("A"));
    t->setColName(1, QStringLiteral("B"));
    t->setColName(2, QStringLiteral("C_mod"));
    t->setColName(3, QStringLiteral("F"));
    t->setAutoRecalcFormulas(true);

    for (int r = 0; r < 4; ++r)
        t->setCell(r, 0, double(r + 1));
    t->setCommand(1, QStringLiteral("col(\"A\")*2+1"));
    t->setCommand(2, QStringLiteral("col(\"B\")^2"));
    t->setCommand(3, QStringLiteral("col(\"C_mod\")-col(\"B\")"));
    t->recalculate();
    pump201(30);

    const double expectedF[4] = { 6.0, 20.0, 42.0, 72.0 };
    for (int r = 0; r < 4; ++r) {
        CHECK201(near201(t->cell(r, 3), expectedF[r]),
                 "c: initial F[" << r << "] = " << t->cell(r, 3));
    }
    CHECK201(t->column(3)->formulaError().isEmpty(), "c: initial F has unexpected error");

    // Delete C_mod -> F should report missing column formulaError
    t->removeCol(QStringList{ QStringLiteral("T3_C_mod") });
    pump201(30);
    Column *colFAfterDel = t->column(QStringLiteral("F"));
    CHECK201(colFAfterDel && !colFAfterDel->formulaError().isEmpty(),
             "c: expected formulaError on F after removing C_mod");

    // Undo via ApplicationWindow::undo() -> C_mod, F values, AND empty formulaError restored
    w->activateSubWindow(t);
    pump201(20);
    w->undo();
    pump201(30);

    Column *colCRestored = t->column(QStringLiteral("C_mod"));
    Column *colFRestored = t->column(QStringLiteral("F"));
    CHECK201(colCRestored && colFRestored, "c: columns not restored on undo");
    if (colFRestored) {
        for (int r = 0; r < 4; ++r) {
            CHECK201(near201(colFRestored->valueAt(r), expectedF[r]) && !colFRestored->isInvalid(r),
                     "c: F[" << r << "] value not restored on undo");
        }
        CHECK201(colFRestored->formulaError().isEmpty(),
                 "c: stale formulaError persisted after undo: "
                         << colFRestored->formulaError().toStdString());
    }

    // Redo -> formulaError returns
    w->redo();
    pump201(30);
    Column *colFAfterRedo = t->column(QStringLiteral("F"));
    CHECK201(colFAfterRedo && !colFAfterRedo->formulaError().isEmpty(),
             "c: formulaError missing after redo of C_mod deletion");

    // Direct QUndoStack::undo() without ScopedUndoReplayGuard -> formulaError also clears
    if (QUndoStack *us = t->d_future_table ? t->d_future_table->undoStack() : nullptr) {
        us->undo();
        pump201(30);
        Column *colFDirect = t->column(QStringLiteral("F"));
        CHECK201(colFDirect && colFDirect->formulaError().isEmpty(),
                 "c: stale formulaError after direct undoStack->undo(): "
                         << (colFDirect ? colFDirect->formulaError().toStdString() : ""));
    }
}

} // namespace

int runSuite201R9RecalcFitAndTableFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g201Failures = 0;

    run201aFitDialogBandsRecalc();
    run201bDataCurveFullColumnGrowth();
    run201cUndoColumnDeletionClearsFormulaError();

    return g201Failures == 0 ? 0 : 1;
}

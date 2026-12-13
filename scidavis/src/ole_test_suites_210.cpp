/***************************************************************************
    File                 : ole_test_suites_210.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 210 (#815 #2):
                           1) FitDialog pasted summary box on default 85x85mm
                              (isij_85mm) graph stays compact inside plot canvas
                              without clipping or overlapping legend (Gauss,
                              Linear, ExpDec1).
                           2) Live Auto Recalc (before & after .sciprj save/reload,
                              including table.set_cell RPC) preserves non-clipped,
                              non-overlapping layout.
                           3) Re-fitting in the same FitDialog and user-moved
                              summary boxes behave cleanly.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FitDialog.h"
#include "Graph.h"
#include "LayoutLint.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "Table.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <qwt_plot_canvas.h>

#include <cmath>
#include <iostream>
#include <memory>

namespace {

int g210Failures = 0;

#define CHECK210(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 210" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g210Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump210(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppWinGuard210
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard210(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->setHeadlessMode(true);
            w->setAttribute(Qt::WA_DontShowOnScreen, true);
            w->applyUserSettings();
            w->pasteFitResultsToPlot = true;
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1280, 860);
            w->show();
            QApplication::setActiveWindow(w);
            pump210(40);
        }
    }
    ~AppWinGuard210()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
            w = nullptr;
        }
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    ApplicationWindow *operator->() const { return w; }
};

bool selectModelInDialog210(FitDialog &dlg, const QString &modelName, int polyOrder = -1)
{
    if (!dlg.jumpToModel(modelName)) {
        const QList<QListWidget *> lists = dlg.findChildren<QListWidget *>();
        if (lists.size() < 2)
            return false;
        lists.at(0)->setCurrentRow(1);
        const QList<QListWidgetItem *> hits =
                lists.at(1)->findItems(modelName, Qt::MatchExactly);
        if (hits.isEmpty())
            return false;
        lists.at(1)->setCurrentItem(hits.first());
    }
    if (polyOrder > 0) {
        if (auto *orderSpin = dlg.findChild<QSpinBox *>(QStringLiteral("fitPolynomOrderSpin")))
            orderSpin->setValue(polyOrder);
    }
    return true;
}

bool runFitDialogModel210(ApplicationWindow *app, Graph *g, const QString &modelName,
                          bool confBand, bool predBand, int polyOrder = -1)
{
    FitDialog dlg(app);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.setGraph(g);
    if (!selectModelInDialog210(dlg, modelName, polyOrder))
        return false;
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
    pump210(35);
    return true;
}

Legend *findSummaryBox210(Graph *g)
{
    if (!g)
        return nullptr;
    for (int tid : g->textMarkerKeys()) {
        Legend *tm = g->textMarker(tid);
        if (tm && tm != g->legend())
            return tm;
    }
    return nullptr;
}

void checkCleanSummaryLayout(MultiLayer *ml, Graph *g, const char *tag)
{
    CHECK210(ml && g && g->plotWidget() && g->plotWidget()->canvas(), tag << ": null graph");
    if (!ml || !g || !g->plotWidget() || !g->plotWidget()->canvas())
        return;

    Legend *box = findSummaryBox210(g);
    CHECK210(box != nullptr, tag << ": summary box missing");
    if (box) {
        const QRect cRect = g->plotWidget()->canvas()->rect();
        const QRect bRect = box->rect();
        CHECK210(cRect.contains(bRect),
                 tag << ": summary box clipped outside canvas (" << bRect.x() << "," << bRect.y()
                     << "," << bRect.width() << "x" << bRect.height() << " vs " << cRect.width()
                     << "x" << cRect.height() << ")");
        if (g->isLegendVisible() && g->legend()) {
            const QRect lRect = g->legend()->rect();
            CHECK210(!bRect.adjusted(1, 1, -1, -1).intersects(lRect.adjusted(1, 1, -1, -1)),
                     tag << ": summary box overlaps legend");
        }
    }

    const LayoutLint::Report rep = LayoutLint::check(ml);
    CHECK210(rep.isClean(),
             tag << ": LayoutLint not clean: "
                 << rep.logLines().join(QStringLiteral(" | ")).toStdString());
}

void run210aGaussSummaryAndReloadRecalc()
{
    QTemporaryDir tmpDir;
    CHECK210(tmpDir.isValid(), "a: temp dir");
    const QString prjPath = tmpDir.filePath(QStringLiteral("fitbox_210a.sciprj"));

    QString mlName;
    QString boxTextBefore;
    {
        AppWinGuard210 w(new ApplicationWindow());
        w->setUiStyleByName(QStringLiteral("origin"), false);
        Table *t = w->newTable(QStringLiteral("Book1"), 30, 3);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColName(2, QStringLiteral("Z"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        for (int r = 0; r < 30; ++r) {
            const double x = double(r + 1);
            const double y = 10.0 + 100.0 * std::exp(-2.0 * std::pow((x - 15.0) / 4.0, 2));
            t->setCell(r, 0, x);
            t->setCell(r, 1, y);
            t->setCell(r, 2, 2.0 * y);
        }

        MultiLayer *ml = w->multilayerPlot(t, QStringList{ QStringLiteral("Book1_Z") },
                                           Graph::LineSymbols, 0, 29, QStringLiteral("Book1_X"));
        CHECK210(ml && ml->activeGraph(), "a: failed to create plot");
        if (!ml || !ml->activeGraph())
            return;
        ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
        ml->show();
        pump210(50);

        Graph *g = ml->activeGraph();
        mlName = ml->objectName();

        CHECK210(runFitDialogModel210(w.w, g, QStringLiteral("Gauss"), true, true),
                 "a: FitDialog Gauss failed");
        checkCleanSummaryLayout(ml, g, "a-initial");

        Legend *box = findSummaryBox210(g);
        CHECK210(box && box->isAutoCallout(), "a: summary box not marked auto-callout");
        CHECK210(box && box->backgroundColor().alpha() == 255,
                 "a: summary box background not opaque");
        if (box) {
            boxTextBefore = box->text();
            CHECK210(g->countRectCurveOverlapSamples(box->rect(), 2) == 0,
                     "a-initial: summary box overlaps curve points");
        }

        // Mutate a point before save
        t->setCell(14, 2, 240.0);
        pump210(50);
        checkCleanSummaryLayout(ml, g, "a-pre-save-mutate");
        if (Legend *boxMut = findSummaryBox210(g)) {
            CHECK210(boxMut->text() != boxTextBefore,
                     "a-pre-save-mutate: summary box text did not update on recalc");
            boxTextBefore = boxMut->text();
        }

        CHECK210(w->writeProjectFile(w->projectFolder(), prjPath), "a: writeProjectFile failed");
    }

    // Reload in fresh ApplicationWindow and mutate via RPC table.set_cell
    AppWinGuard210 w2(new ApplicationWindow());
    CHECK210(w2->loadProject(prjPath), "a: loadProject failed");
    pump210(50);
    MultiLayer *mlR = qobject_cast<MultiLayer *>(w2->window(mlName));
    Graph *gR = mlR ? mlR->activeGraph() : nullptr;
    checkCleanSummaryLayout(mlR, gR, "a-after-reload");

    PythonAutomationServer srv(w2.w);
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 21001;
    req[QStringLiteral("method")] = QStringLiteral("table.set_cell");
    req[QStringLiteral("params")] = QJsonObject{
        { QStringLiteral("table"), QStringLiteral("Book1") },
        { QStringLiteral("row"), 14 },
        { QStringLiteral("col"), QStringLiteral("Z") },
        { QStringLiteral("value"), 300.0 },
    };
    const QJsonObject resp = srv.handleRpcRequest(req);
    CHECK210(resp.contains(QStringLiteral("result")), "a-reload-mutate: table.set_cell failed");
    pump210(50);

    checkCleanSummaryLayout(mlR, gR, "a-after-reload-mutate");
    if (Legend *boxAfter = findSummaryBox210(gR)) {
        CHECK210(boxAfter->text() != boxTextBefore,
                 "a-after-reload-mutate: summary box text did not update after reload+mutate");
    }
}

void run210bModelsAndUiModesOn85mm()
{
    const char *uiStyles[] = { "origin", "torigraph" };
    const char *models[] = { "Linear", "ExpDec1" };

    for (const char *uiStyle : uiStyles) {
        for (const char *modelName : models) {
            QTemporaryDir tmpDir;
            CHECK210(tmpDir.isValid(), "b: temp dir");
            const QString prjPath = tmpDir.filePath(
                    QStringLiteral("fitbox_210b_%1_%2.sciprj").arg(uiStyle, modelName));
            QString mlName;
            QString beforeTxt;

            {
                AppWinGuard210 w(new ApplicationWindow());
                w->setUiStyleByName(QString::fromLatin1(uiStyle), false);
                Table *t = w->newTable(QStringLiteral("Book1"), 20, 2);
                t->setColName(0, QStringLiteral("X"));
                t->setColName(1, QStringLiteral("Y"));
                t->setColPlotDesignation(0, SciDAVis::X);
                t->setColPlotDesignation(1, SciDAVis::Y);
                const bool isLinear = (QLatin1String(modelName) == QLatin1String("Linear"));
                for (int r = 0; r < 20; ++r) {
                    const double x = double(r + 1);
                    const double y =
                            isLinear ? (3.0 * x + 5.0) : (5.0 + 80.0 * std::exp(-x / 5.0));
                    t->setCell(r, 0, x);
                    t->setCell(r, 1, y);
                }

                MultiLayer *ml = w->multilayerPlot(
                        t, QStringList{ QStringLiteral("Book1_Y") }, Graph::LineSymbols, 0, 19,
                        QStringLiteral("Book1_X"));
                CHECK210(ml && ml->activeGraph(), "b: plot failed " << uiStyle << " " << modelName);
                if (!ml || !ml->activeGraph())
                    continue;
                ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                ml->show();
                pump210(40);
                Graph *g = ml->activeGraph();
                mlName = ml->objectName();

                const QString dlgModel = isLinear ? QStringLiteral("Polynomial")
                                                  : QString::fromLatin1(modelName);
                CHECK210(runFitDialogModel210(w.w, g, dlgModel, true, true, isLinear ? 1 : -1),
                         "b: FitDialog failed " << uiStyle << " " << modelName);
                const std::string tag0 =
                        std::string("b-") + uiStyle + "-" + modelName + "-init";
                checkCleanSummaryLayout(ml, g, tag0.c_str());
                if (Legend *b = findSummaryBox210(g))
                    beforeTxt = b->text();

                CHECK210(w->writeProjectFile(w->projectFolder(), prjPath), "b: save failed");
            }

            AppWinGuard210 w2(new ApplicationWindow());
            CHECK210(w2->loadProject(prjPath), "b: open failed");
            pump210(40);
            MultiLayer *mlR = qobject_cast<MultiLayer *>(w2->window(mlName));
            Graph *gR = mlR ? mlR->activeGraph() : nullptr;
            if (Table *tR = w2->table(QStringLiteral("Book1"))) {
                tR->setCell(9, 1, 95.0);
                pump210(40);
            }
            const std::string tag1 =
                    std::string("b-") + uiStyle + "-" + modelName + "-reload-mutate";
            checkCleanSummaryLayout(mlR, gR, tag1.c_str());
            if (Legend *bAfter = findSummaryBox210(gR)) {
                CHECK210(bAfter->text() != beforeTxt,
                         tag1 << ": summary text did not update");
            }
        }
    }
}

void run210cRefitInDialogAndUserMovedPreservation()
{
    AppWinGuard210 w(new ApplicationWindow());
    Table *t = w->newTable(QStringLiteral("Book1"), 25, 2);
    t->setColName(0, QStringLiteral("X"));
    t->setColName(1, QStringLiteral("Y"));
    t->setColPlotDesignation(0, SciDAVis::X);
    t->setColPlotDesignation(1, SciDAVis::Y);
    for (int r = 0; r < 25; ++r) {
        const double x = double(r + 1);
        t->setCell(r, 0, x);
        t->setCell(r, 1, 10.0 + 100.0 * std::exp(-2.0 * std::pow((x - 13.0) / 3.5, 2)));
    }
    MultiLayer *ml = w->multilayerPlot(t, QStringList{ QStringLiteral("Book1_Y") },
                                       Graph::LineSymbols, 0, 24, QStringLiteral("Book1_X"));
    CHECK210(ml && ml->activeGraph(), "c: failed to create plot");
    if (!ml || !ml->activeGraph())
        return;
    ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
    ml->show();
    pump210(40);
    Graph *g = ml->activeGraph();

    // Run Polynomial (order 1 = Linear) then Gauss in the SAME FitDialog instance
    {
        FitDialog dlg(w.w);
        dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
        dlg.setGraph(g);
        CHECK210(selectModelInDialog210(dlg, QStringLiteral("Polynomial"), 1),
                 "c: select Polynomial");
        dlg.showFitPage();
        if (auto *btnOk = dlg.findChild<QPushButton *>(QStringLiteral("fitConvergeButton")))
            btnOk->click();
        pump210(30);
        checkCleanSummaryLayout(ml, g, "c-first-linear");

        dlg.showEditPage();
        CHECK210(selectModelInDialog210(dlg, QStringLiteral("Gauss")), "c: select Gauss");
        dlg.showFitPage();
        if (auto *btnOk = dlg.findChild<QPushButton *>(QStringLiteral("fitConvergeButton")))
            btnOk->click();
        pump210(30);
        dlg.close();
        checkCleanSummaryLayout(ml, g, "c-second-gauss");
    }

    // Mark the summary box as user-moved near top-left inside canvas and mutate to shrink Y autoscale
    Legend *box = findSummaryBox210(g);
    CHECK210(box != nullptr, "c: summary box missing before user move");
    if (box) {
        box->setOrigin(QPoint(12, 12));
        box->setAutoCalloutMark(Legend::AutoCalloutMark::User);
        g->replot();
        t->setCell(12, 1, 50.0);
        pump210(40);
        const QRect cRect = g->plotWidget()->canvas()->rect();
        CHECK210(cRect.contains(box->rect()),
                 "c-user-moved: summary box flew outside canvas on Y scale change");
        CHECK210(box->autoCalloutMark() == Legend::AutoCalloutMark::User,
                 "c-user-moved: lost User callout mark across recalc");
    }
}

} // namespace

int runSuite210R15FitSummaryBoxFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g210Failures = 0;

    run210aGaussSummaryAndReloadRecalc();
    run210bModelsAndUiModesOn85mm();
    run210cRefitInDialogAndUserMovedPreservation();

    if (g210Failures == 0)
        std::cout << "[PASS] Suite 210: R15 FitSummaryBox layout & reload/recalc tests passed."
                  << std::endl;
    else
        std::cerr << "[FAIL] Suite 210: " << g210Failures << " failure(s)." << std::endl;

    return g210Failures;
}

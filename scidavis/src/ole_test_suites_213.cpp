/***************************************************************************
    File                 : ole_test_suites_213.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 213 (#874):
                           213a: FitDialog Gauss (30 rows, isij_85mm, CI+PI ->
                                 6 curves) -> app.save_project() -> fresh
                                 app.open_project() -> table.set_cell(14,"Y",125)
                                 -> graph.inspect().healthy == true (0 warnings,
                                 no CALLOUT_OVERLAPS_DATA / LEGEND_OVERLAPS_DATA),
                                 LayoutLint clean, 6 curves / 2 bands, valid CI/PI.
                           213b: ExpDec1 (20 rows, isij_85mm, CI+PI) -> save/open
                                 -> Y[0]=85.0 -> healthy == true, LayoutLint clean.
                           213c: User-positioned summary box (AutoCalloutMark::User)
                                 and user-moved legend stay pinned across recalc,
                                 while auto-placed legend avoids curve collisions.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FitDialog.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "LayoutLint.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "Table.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <qwt_plot_canvas.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

namespace {

int g213Failures = 0;

#define CHECK213(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 213" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g213Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump213(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppGuard213
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppGuard213(ApplicationWindow *w)
        : win(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (win) {
            win->setHeadlessMode(true);
            win->setAttribute(Qt::WA_DontShowOnScreen, true);
            win->applyUserSettings();
            win->switchToEnglish();
            win->pasteFitResultsToPlot = true;
            win->confirmCloseTable = false;
            win->confirmCloseMatrix = false;
            win->confirmClosePlot2D = false;
            win->confirmClosePlot3D = false;
            win->confirmCloseFolder = false;
            win->confirmCloseNotes = false;
            win->resize(1280, 860);
            win->show();
            QApplication::setActiveWindow(win);
            pump213(35);
        }
    }
    ~AppGuard213()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            win = nullptr;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    AppGuard213(const AppGuard213 &) = delete;
    AppGuard213 &operator=(const AppGuard213 &) = delete;
};

struct Rpc213
{
    PythonAutomationServer *srv = nullptr;
    int id = 21300;
    QJsonObject call(const QString &method, const QJsonObject &params)
    {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++id;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        const QJsonObject resp = srv->handleRpcRequest(req);
        QCoreApplication::processEvents();
        return resp;
    }
};

std::string compact213(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

MultiLayer *findMultiLayer213(ApplicationWindow *win, const QString &name)
{
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw);
    }
    return nullptr;
}

Legend *findSummaryBox213(Graph *g)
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

bool runFitDialogModel213(ApplicationWindow *app, Graph *g, const QString &modelName,
                          bool confBand, bool predBand)
{
    FitDialog dlg(app);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.setGraph(g);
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
    pump213(40);
    return true;
}

bool verifyBandOrdering213(Graph *g, const QString &srcTitle, const QString &fitTitle)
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
    const int n = std::min({ int(cFit->dataSize()), int(cPredHi->dataSize()),
                             int(cPredLo->dataSize()), int(cConfHi->dataSize()),
                             int(cConfLo->dataSize()) });
    if (n < 5)
        return false;
    for (int i = 0; i < n; ++i) {
        const double yf = cFit->y(i);
        const double ch = cConfHi->y(i);
        const double cl = cConfLo->y(i);
        const double ph = cPredHi->y(i);
        const double pl = cPredLo->y(i);
        if (!std::isfinite(yf) || !std::isfinite(ch) || !std::isfinite(cl) || !std::isfinite(ph)
            || !std::isfinite(pl)) {
            return false;
        }
        if (ph + 1e-9 < ch || ch + 1e-9 < yf || yf + 1e-9 < cl || cl + 1e-9 < pl)
            return false;
    }
    return true;
}

void assertGraphHealthy213(Rpc213 &rpc, MultiLayer *ml, const QString &gName, const char *tag)
{
    CHECK213(ml && ml->activeGraph(), tag << ": null MultiLayer/Graph");
    if (!ml || !ml->activeGraph())
        return;
    const QJsonObject insp = rpc.call(QStringLiteral("graph.inspect"),
                                      QJsonObject{ { QStringLiteral("graph"), gName } })
                                     .value(QStringLiteral("result"))
                                     .toObject();
    const QJsonArray warns = insp.value(QStringLiteral("warnings")).toArray();
    CHECK213(insp.value(QStringLiteral("healthy")).toBool(false) && warns.isEmpty(),
             tag << ": graph.inspect not healthy: " << compact213(insp));

    const LayoutLint::Report lint = LayoutLint::check(ml);
    CHECK213(lint.isClean(),
             tag << ": LayoutLint not clean: "
                 << lint.logLines().join(QStringLiteral(" | ")).toStdString());
}

void runFitReloadMutateCase(const char *tag, const QString &tblName, int nRows,
                            const QString &modelName, bool isGauss, int mutRow, double mutVal)
{
    QTemporaryDir tmpDir;
    CHECK213(tmpDir.isValid(), tag << ": temp dir");
    const QString prjPath = tmpDir.filePath(QStringLiteral("suite213_%1.sciprj").arg(tag));

    QString mlName;
    QString srcTitle;
    QString fitTitle;
    QString summaryBefore;

    {
        AppGuard213 app(new ApplicationWindow());
        PythonAutomationServer srv(app.win);
        Rpc213 rpc{ &srv };

        Table *t = app.win->newTable(tblName, nRows, 2);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < nRows; ++r) {
            const double x = double(r + 1);
            const double y = isGauss
                    ? (10.0 + 100.0 * std::exp(-2.0 * std::pow((x - 15.0) / 4.0, 2)))
                    : (5.0 + 70.0 * std::exp(-x / 5.0));
            t->setCell(r, 0, x);
            t->setCell(r, 1, y);
        }

        srcTitle = tblName + QStringLiteral("_Y");
        MultiLayer *ml = app.win->multilayerPlot(t, QStringList{ srcTitle }, Graph::LineSymbols, 0,
                                                 nRows - 1, tblName + QStringLiteral("_X"));
        CHECK213(ml && ml->activeGraph(), tag << ": failed to create plot");
        if (!ml || !ml->activeGraph())
            return;
        ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
        ml->show();
        pump213(45);

        Graph *g = ml->activeGraph();
        mlName = ml->objectName();

        CHECK213(runFitDialogModel213(app.win, g, modelName, true, true),
                 tag << ": FitDialog failed");
        CHECK213(g->curves() == 6 && g->shadedBandCount() == 2,
                 tag << ": expected 6 curves / 2 bands initially, got " << g->curves() << "/"
                     << g->shadedBandCount());
        fitTitle = g->curve(1) ? g->curve(1)->title().text() : QString();
        CHECK213(!fitTitle.isEmpty(), tag << ": missing fit curve title");
        CHECK213(verifyBandOrdering213(g, srcTitle, fitTitle),
                 tag << ": initial CI/PI ordering invalid");

        Legend *box = findSummaryBox213(g);
        CHECK213(box != nullptr && box->isAutoCallout(),
                 tag << ": initial summary box missing or not AutoCallout");
        if (box)
            summaryBefore = box->text();

        assertGraphHealthy213(rpc, ml, mlName, (std::string(tag) + "-initial").c_str());

        const QJsonObject saveResp = rpc.call(QStringLiteral("app.save_project"),
                                              QJsonObject{ { QStringLiteral("path"), prjPath } });
        CHECK213(!saveResp.contains(QStringLiteral("error")),
                 tag << ": app.save_project failed: " << compact213(saveResp));
    }

    {
        AppGuard213 app2(new ApplicationWindow());
        PythonAutomationServer srv2(app2.win);
        Rpc213 rpc2{ &srv2 };

        const QJsonObject openResp = rpc2.call(QStringLiteral("app.open_project"),
                                               QJsonObject{ { QStringLiteral("path"), prjPath } });
        CHECK213(!openResp.contains(QStringLiteral("error")),
                 tag << ": app.open_project failed: " << compact213(openResp));
        pump213(45);

        MultiLayer *ml2 = findMultiLayer213(app2.win, mlName);
        Graph *g2 = ml2 ? ml2->activeGraph() : nullptr;
        CHECK213(ml2 && g2, tag << ": reopened graph missing");
        if (!ml2 || !g2)
            return;

        assertGraphHealthy213(rpc2, ml2, mlName, (std::string(tag) + "-after-open").c_str());

        const QJsonObject setResp = rpc2.call(QStringLiteral("table.set_cell"),
                                              QJsonObject{ { QStringLiteral("table"), tblName },
                                                           { QStringLiteral("row"), mutRow },
                                                           { QStringLiteral("col"),
                                                             QStringLiteral("Y") },
                                                           { QStringLiteral("value"), mutVal } });
        CHECK213(!setResp.contains(QStringLiteral("error")),
                 tag << ": table.set_cell failed: " << compact213(setResp));
        pump213(55);

        CHECK213(g2->curves() == 6 && g2->shadedBandCount() == 2,
                 tag << ": orphaned curves after reload+mutate (curves=" << g2->curves()
                     << ", bands=" << g2->shadedBandCount() << ")");
        CHECK213(verifyBandOrdering213(g2, srcTitle, fitTitle),
                 tag << ": CI/PI ordering invalid after reload+mutate");

        Legend *box2 = findSummaryBox213(g2);
        CHECK213(box2 != nullptr, tag << ": summary box missing after reload+mutate");
        if (box2) {
            CHECK213(box2->text() != summaryBefore,
                     tag << ": summary box did not update after reload+mutate");
        }

        assertGraphHealthy213(rpc2, ml2, mlName, (std::string(tag) + "-after-mutate").c_str());
    }
}

void run213cUserPinnedAndAutoLegend()
{
    QTemporaryDir tmpDir;
    CHECK213(tmpDir.isValid(), "c: temp dir");
    const QString prjPath = tmpDir.filePath(QStringLiteral("suite213c.sciprj"));

    QString mlName;
    const QPoint pinnedBoxOrigin(18, 28);
    QPoint userLegOrigin;

    {
        AppGuard213 app(new ApplicationWindow());
        Table *t = app.win->newTable(QStringLiteral("T_UserPin"), 30, 2);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < 30; ++r) {
            const double x = double(r + 1);
            const double y = 10.0 + 100.0 * std::exp(-2.0 * std::pow((x - 15.0) / 4.0, 2));
            t->setCell(r, 0, x);
            t->setCell(r, 1, y);
        }

        MultiLayer *ml = app.win->multilayerPlot(t, QStringList{ QStringLiteral("T_UserPin_Y") },
                                                 Graph::LineSymbols, 0, 29,
                                                 QStringLiteral("T_UserPin_X"));
        CHECK213(ml && ml->activeGraph(), "c: failed to create plot");
        if (!ml || !ml->activeGraph())
            return;
        ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
        ml->show();
        pump213(40);
        Graph *g = ml->activeGraph();
        mlName = ml->objectName();

        CHECK213(runFitDialogModel213(app.win, g, QStringLiteral("Gauss"), true, true),
                 "c: FitDialog failed");

        Legend *box = findSummaryBox213(g);
        CHECK213(box != nullptr, "c: summary box missing");
        if (box) {
            box->setOrigin(pinnedBoxOrigin);
            box->setAutoCalloutMark(Legend::AutoCalloutMark::User);
        }
        if (g->legend() && g->plotWidget()) {
            userLegOrigin = QPoint(24, 130);
            g->legend()->setOrigin(userLegOrigin);
            g->plotWidget()->setProperty("_toriLegendAnchor", QVariant());
            g->captureLegendRelativePos();
        }
        g->replot();
        CHECK213(app.win->writeProjectFile(app.win->projectFolder(), prjPath),
                 "c: writeProjectFile failed");
    }

    {
        AppGuard213 app2(new ApplicationWindow());
        CHECK213(app2.win->loadProject(prjPath), "c: loadProject failed");
        pump213(40);
        MultiLayer *ml2 = findMultiLayer213(app2.win, mlName);
        Graph *g2 = ml2 ? ml2->activeGraph() : nullptr;
        Table *t2 = app2.win->table(QStringLiteral("T_UserPin"));
        CHECK213(ml2 && g2 && t2, "c: reopened objects missing");
        if (!ml2 || !g2 || !t2)
            return;

        Legend *boxBeforeMut = findSummaryBox213(g2);
        const QPoint boxBefore = boxBeforeMut ? boxBeforeMut->rect().topLeft() : QPoint();
        const QPoint legBefore = g2->legend() ? g2->legend()->rect().topLeft() : QPoint();
        t2->setCell(14, 1, 125.0);
        pump213(50);

        Legend *box2 = findSummaryBox213(g2);
        CHECK213(box2 && box2->autoCalloutMark() == Legend::AutoCalloutMark::User,
                 "c: User callout mark lost after recalc");
        if (box2 && g2->plotWidget() && g2->plotWidget()->canvas()) {
            const QRect cRect = g2->plotWidget()->canvas()->rect();
            const QRect bRect = box2->rect();
            CHECK213(cRect.contains(bRect),
                     "c: User summary box outside canvas after recalc");
            CHECK213(std::abs(bRect.left() - boxBefore.x()) <= 6,
                     "c: User summary box X moved away from user origin ("
                             << bRect.left() << " vs " << boxBefore.x() << ")");
        }
        if (g2->legend()) {
            const QPoint legAfter = g2->legend()->rect().topLeft();
            CHECK213(!g2->plotWidget()->property("_toriLegendAnchor").isValid(),
                     "c: user-moved legend anchor unexpectedly restored");
            CHECK213((legAfter - legBefore).manhattanLength() <= 6,
                     "c: user-moved legend unexpectedly moved by RecalcEngine");
        }

        // With yLeft locked (no autoscale shift), User box must stay at the exact pixel origin
        if (box2 && g2->plotWidget() && g2->plotWidget()->canvas()) {
            const QPoint exactOrigin(22, 48);
            box2->setOrigin(exactOrigin);
            g2->setAxisUserLocked(QwtPlot::yLeft, true);
            g2->replot();
            t2->setCell(14, 1, 115.0);
            pump213(50);
            const QPoint actualExact = box2->rect().topLeft();
            CHECK213((actualExact - exactOrigin).manhattanLength() <= 2,
                     "c: User summary box moved with locked axis ("
                             << actualExact.x() << "," << actualExact.y() << " vs "
                             << exactOrigin.x() << "," << exactOrigin.y() << ")");
        }
    }

    // Verify auto-placed legend (LegendAutoAvoidData) avoids curve collision after live recalc
    {
        AppGuard213 app3(new ApplicationWindow());
        PythonAutomationServer srv3(app3.win);
        Rpc213 rpc3{ &srv3 };

        app3.win->pasteFitResultsToPlot = false;
        Table *t3 = app3.win->newTable(QStringLiteral("T_AutoLeg"), 20, 2);
        t3->setColName(0, QStringLiteral("X"));
        t3->setColName(1, QStringLiteral("Y"));
        t3->setColPlotDesignation(0, SciDAVis::X);
        t3->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < 20; ++r) {
            const double x = double(r + 1);
            t3->setCell(r, 0, x);
            t3->setCell(r, 1, 2.0 * x + 5.0);
        }
        MultiLayer *ml3 = app3.win->multilayerPlot(
                t3, QStringList{ QStringLiteral("T_AutoLeg_Y") }, Graph::LineSymbols, 0, 19,
                QStringLiteral("T_AutoLeg_X"));
        CHECK213(ml3 && ml3->activeGraph(), "c-autoleg: failed to create plot");
        if (!ml3 || !ml3->activeGraph())
            return;
        ml3->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
        ml3->show();
        pump213(40);

        Graph *g3 = ml3->activeGraph();
        const QString g3Name = ml3->objectName();
        CHECK213(runFitDialogModel213(app3.win, g3, QStringLiteral("ExpDec1"), true, true),
                 "c-autoleg: FitDialog failed");
        g3->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 10);
        pump213(35);

        // Spike row 18 so curve shoots into TopRight / right side; auto legend must avoid overlap
        t3->setCell(18, 1, 220.0);
        pump213(50);

        assertGraphHealthy213(rpc3, ml3, g3Name, "c-autoleg-after-spike");
    }
}

} // namespace

int runSuite213RecalcAutoAvoidAfterReload(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g213Failures = 0;
    std::cout << "[INFO] Running Suite 213: #874 RecalcEngine auto-avoid after reload & mutate..."
              << std::endl;

    runFitReloadMutateCase("a-gauss", QStringLiteral("T_Gauss"), 30, QStringLiteral("Gauss"), true,
                           14, 125.0);
    runFitReloadMutateCase("b-expdec1", QStringLiteral("T_ExpDec1"), 20,
                           QStringLiteral("ExpDec1"), false, 0, 85.0);
    run213cUserPinnedAndAutoLegend();

    if (g213Failures == 0) {
        std::cout << "[PASS] Suite 213: All #874 recalc auto-avoid checks passed." << std::endl;
        return 0;
    }
    std::cerr << "[FAIL] Suite 213: " << g213Failures << " failure(s)." << std::endl;
    return g213Failures;
}

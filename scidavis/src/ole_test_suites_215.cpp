/***************************************************************************
    File                 : ole_test_suites_215.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 215 (#922 #2):
                           215a: FitDialog ExpDec1 + 95% CI/PI -> graph.export_ole
                                 (embed_scope="graph", omits T_FitLive_FitNL1) ->
                                 extract ToriGraphProject -> reload in fresh
                                 ApplicationWindow -> verify linkResultTable == nullptr,
                                 table.set_cell(0, "Y", 250.0) triggers live auto-recalc
                                 (6 curves / 2 bands / 0 orphans, R^2 ~ 0.9841, healthy,
                                 LayoutLint clean), and app.recalculate() leaves T_FitLive
                                 raw X/Y data untouched.
                           215b: Exact-name resolution & resultTable != srcTable guards in
                                 RecalcEngine: missing prefix-matching resultTable /
                                 self-aliasing XML / worksheet-only links / registerLink /
                                 appendProject with omitted resultTable.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FitDialog.h"
#include "Graph.h"
#include "LayoutLint.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "OleServer.h"
#include "PlotCurve.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "Table.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g215Failures = 0;

#define CHECK215(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 215" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g215Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump215(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppGuard215
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppGuard215(ApplicationWindow *w)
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
            pump215(35);
        }
    }
    ~AppGuard215()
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
    AppGuard215(const AppGuard215 &) = delete;
    AppGuard215 &operator=(const AppGuard215 &) = delete;
};

struct Rpc215
{
    PythonAutomationServer *srv = nullptr;
    int id = 21500;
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

std::string compact215(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

Table *findExactTable215(ApplicationWindow *win, const QString &name)
{
    if (!win)
        return nullptr;
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->inherits("Table") && mw->name() == name)
            return static_cast<Table *>(mw);
    }
    for (MyWidget *hw : win->hiddenWindows) {
        if (hw && hw->inherits("Table") && hw->name() == name)
            return static_cast<Table *>(hw);
    }
    return nullptr;
}

MultiLayer *findMultiLayer215(ApplicationWindow *win, const QString &name)
{
    if (!win)
        return nullptr;
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw);
    }
    return nullptr;
}

Legend *findSummaryBox215(Graph *g)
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

bool extractR2FromSummary215(const QString &text, double *outR2)
{
    static const QRegularExpression rx(QStringLiteral(
            "R(?:\\^2|\\x{00B2})\\s*=\\s*([-+]?\\d+(?:\\.\\d+)?(?:[eE][-+]?\\d+)?)"));
    const QRegularExpressionMatch m = rx.match(text);
    if (!m.hasMatch())
        return false;
    bool ok = false;
    const double val = m.captured(1).toDouble(&ok);
    if (ok && outR2)
        *outR2 = val;
    return ok;
}

bool runFitDialogExpDec1WithBands215(ApplicationWindow *app, Graph *g)
{
    FitDialog dlg(app);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.setGraph(g);
    const QString modelName = QStringLiteral("ExpDec1");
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
        cbConf->setChecked(true);
    else
        return false;
    if (auto *cbPred = dlg.findChild<QCheckBox *>(QStringLiteral("fitPredBandCheck")))
        cbPred->setChecked(true);
    else
        return false;
    if (auto *btnOk = dlg.findChild<QPushButton *>(QStringLiteral("fitConvergeButton")))
        btnOk->click();
    else
        dlg.accept();
    dlg.close();
    pump215(45);
    return true;
}

bool verifyBandOrdering215(Graph *g, const QString &srcTitle, const QString &fitTitle)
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

void assertGraphHealthy215(Rpc215 &rpc, MultiLayer *ml, const QString &gName, const char *tag)
{
    CHECK215(ml && ml->activeGraph(), tag << ": null MultiLayer/Graph");
    if (!ml || !ml->activeGraph())
        return;
    const QJsonObject insp = rpc.call(QStringLiteral("graph.inspect"),
                                      QJsonObject{ { QStringLiteral("graph"), gName } })
                                     .value(QStringLiteral("result"))
                                     .toObject();
    const QJsonArray warns = insp.value(QStringLiteral("warnings")).toArray();
    CHECK215(insp.value(QStringLiteral("healthy")).toBool(false) && warns.isEmpty(),
             tag << ": graph.inspect not healthy: " << compact215(insp));

    const LayoutLint::Report lint = LayoutLint::check(ml);
    CHECK215(lint.isClean(),
             tag << ": LayoutLint not clean: "
                 << lint.logLines().join(QStringLiteral(" | ")).toStdString());
}

void run215aOleGraphScopeReloadRecalc()
{
    QTemporaryDir tmpDir;
    CHECK215(tmpDir.isValid(), "a: temp dir");
    const QString oleBinPath = tmpDir.filePath(QStringLiteral("fit_live_ole.bin"));
    const QString oleSciprjPath = tmpDir.filePath(QStringLiteral("ole_extracted.sciprj"));

    const int nRows = 20;
    const QString tblName = QStringLiteral("T_FitLive");
    QString graphName = QStringLiteral("G_FitLive");
    const QString srcTitle = tblName + QStringLiteral("_Y");
    QString fitTitle;
    QString summaryBefore;
    std::vector<double> expectedX(size_t(nRows), 0.0);
    std::vector<double> expectedY(size_t(nRows), 0.0);

    {
        AppGuard215 app(new ApplicationWindow());
        PythonAutomationServer srv(app.win);
        Rpc215 rpc{ &srv };

        CHECK215(app.win->setUiStyleByName(QStringLiteral("origin"), false),
                 "a: setUiStyleByName('origin') failed");
        Table *t = app.win->newTable(tblName, nRows, 2);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < nRows; ++r) {
            const double x = double(r + 1);
            const double y = 5.0 + 70.0 * std::exp(-x / 5.0);
            expectedX[size_t(r)] = x;
            expectedY[size_t(r)] = y;
            t->setCell(r, 0, x);
            t->setCell(r, 1, y);
        }

        MultiLayer *ml = app.win->multilayerPlot(t, QStringList{ srcTitle }, Graph::LineSymbols, 0,
                                                 nRows - 1, tblName + QStringLiteral("_X"));
        CHECK215(ml && ml->activeGraph(), "a: failed to create G_FitLive");
        if (!ml || !ml->activeGraph())
            return;
        app.win->renameWindow(ml, graphName);
        graphName = ml->name();
        ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
        ml->show();
        pump215(45);

        Graph *g = ml->activeGraph();
        CHECK215(runFitDialogExpDec1WithBands215(app.win, g), "a: FitDialog ExpDec1 failed");
        CHECK215(g->curves() == 6 && g->shadedBandCount() == 2,
                 "a: expected 6 curves / 2 bands initially, got " << g->curves() << "/"
                                                                   << g->shadedBandCount());
        fitTitle = g->curve(1) ? g->curve(1)->title().text() : QString();
        CHECK215(!fitTitle.isEmpty(), "a: missing fit curve title");
        CHECK215(verifyBandOrdering215(g, srcTitle, fitTitle), "a: initial CI/PI invalid");

        Table *fitResTbl = findExactTable215(app.win, QStringLiteral("T_FitLive_FitNL1"));
        CHECK215(fitResTbl != nullptr, "a: expected T_FitLive_FitNL1 summary table before export");

        Legend *box = findSummaryBox215(g);
        CHECK215(box != nullptr, "a: initial summary box missing");
        if (box)
            summaryBefore = box->text();

        assertGraphHealthy215(rpc, ml, graphName, "a-initial");

        const QJsonObject oleResp = rpc.call(
                QStringLiteral("graph.export_ole"),
                QJsonObject{ { QStringLiteral("graph"), graphName },
                             { QStringLiteral("ole_path"), oleBinPath },
                             { QStringLiteral("embed_scope"), QStringLiteral("graph") },
                             { QStringLiteral("include_base64"), false } });
        CHECK215(!oleResp.contains(QStringLiteral("error")),
                 "a: graph.export_ole failed: " << compact215(oleResp));
        CHECK215(QFileInfo::exists(oleBinPath), "a: ole_path not created");

        QFile fBin(oleBinPath);
        CHECK215(fBin.open(QIODevice::ReadOnly), "a: failed to read oleBinPath");
        const QByteArray oleBytes = fBin.readAll();
        fBin.close();

        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, SIZE_T(oleBytes.size()));
        CHECK215(hg != nullptr, "a: GlobalAlloc failed");
        if (hg) {
            memcpy(GlobalLock(hg), oleBytes.constData(), size_t(oleBytes.size()));
            GlobalUnlock(hg);
            Microsoft::WRL::ComPtr<ILockBytes> lb;
            CHECK215(SUCCEEDED(CreateILockBytesOnHGlobal(hg, TRUE, &lb)),
                     "a: CreateILockBytesOnHGlobal failed");
            Microsoft::WRL::ComPtr<IStorage> stg;
            CHECK215(SUCCEEDED(StgOpenStorageOnILockBytes(lb.Get(), nullptr,
                                                          STGM_READ | STGM_SHARE_EXCLUSIVE,
                                                          nullptr, 0, &stg)),
                     "a: StgOpenStorageOnILockBytes failed");
            SciDAVisOle::OleGraphPayload payload;
            CHECK215(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg.Get(), &payload)),
                     "a: loadPayloadFromStorage failed");
            const QString projText = QString::fromUtf8(payload.projectBytes);
            CHECK215(projText.contains(QStringLiteral("<ToriRecalcLinks")),
                     "a: OLE stream missing <ToriRecalcLinks>");
            CHECK215(projText.contains(QStringLiteral("resultTable=&quot;T_FitLive_FitNL1&quot;")),
                     "a: expected OLE stream to preserve resultTable attr for legacy parity check");
            CHECK215(findExactTable215(app.win, QStringLiteral("T_FitLive_FitNL1")) != nullptr
                             && !projText.contains(QStringLiteral("T_FitLive_FitNL1\t")),
                     "a: embed_scope=graph should omit T_FitLive_FitNL1 table definition");

            QFile fOut(oleSciprjPath);
            CHECK215(fOut.open(QIODevice::WriteOnly), "a: failed to write oleSciprjPath");
            if (fOut.isOpen()) {
                fOut.write(payload.projectBytes);
                fOut.close();
            }
        }
    }

    // Reload extracted OLE ToriGraphProject in a fresh ApplicationWindow
    {
        AppGuard215 app2(new ApplicationWindow());
        CHECK215(app2.win->setUiStyleByName(QStringLiteral("origin"), false),
                 "a: app2 setUiStyleByName('origin') failed");
        PythonAutomationServer srv2(app2.win);
        Rpc215 rpc2{ &srv2 };

        const QJsonObject openResp = rpc2.call(
                QStringLiteral("app.open_project"),
                QJsonObject{ { QStringLiteral("path"), oleSciprjPath } });
        CHECK215(!openResp.contains(QStringLiteral("error")),
                 "a: app.open_project(OLE) failed: " << compact215(openResp));
        pump215(45);

        Table *t2 = findExactTable215(app2.win, tblName);
        MultiLayer *ml2 = findMultiLayer215(app2.win, graphName);
        Graph *g2 = ml2 ? ml2->activeGraph() : nullptr;
        CHECK215(t2 && ml2 && g2, "a: reloaded T_FitLive or G_FitLive missing");
        if (!t2 || !ml2 || !g2)
            return;

        CHECK215(findExactTable215(app2.win, QStringLiteral("T_FitLive_FitNL1")) == nullptr,
                 "a: T_FitLive_FitNL1 should be absent in embed_scope=graph OLE stream");

        RecalcManager *rm2 = RecalcManager::instance(app2.win);
        const QVector<int> ids2 = rm2 ? rm2->linkIds(g2) : QVector<int>();
        CHECK215(ids2.size() == 1, "a: expected 1 recalc link on G_FitLive, got " << ids2.size());
        if (!ids2.isEmpty()) {
            CHECK215(rm2->linkResultTable(ids2.first()) == nullptr,
                     "a: omitted resultTable must resolve to nullptr, NOT T_FitLive!");
        }

        // Mutate row 0 Y = 250.0 -> must trigger live auto-recalc!
        expectedY[0] = 250.0;
        const QJsonObject setResp = rpc2.call(
                QStringLiteral("table.set_cell"),
                QJsonObject{ { QStringLiteral("table"), tblName },
                             { QStringLiteral("row"), 0 },
                             { QStringLiteral("col"), QStringLiteral("Y") },
                             { QStringLiteral("value"), 250.0 } });
        CHECK215(!setResp.contains(QStringLiteral("error")),
                 "a: table.set_cell failed: " << compact215(setResp));
        pump215(60);

        CHECK215(g2->curves() == 6 && g2->shadedBandCount() == 2,
                 "a: expected 6 curves / 2 bands after live mutate, got " << g2->curves() << "/"
                                                                          << g2->shadedBandCount());
        CHECK215(verifyBandOrdering215(g2, srcTitle, fitTitle),
                 "a: CI/PI ordering invalid after live mutate");

        Legend *box2 = findSummaryBox215(g2);
        CHECK215(box2 != nullptr, "a: summary box missing after live mutate");
        double r2Before = 0.0;
        extractR2FromSummary215(summaryBefore, &r2Before);
        double r2After = 0.0;
        if (box2) {
            CHECK215(box2->text() != summaryBefore,
                     "a: summary box did not auto-recalculate after set_cell");
            CHECK215(extractR2FromSummary215(box2->text(), &r2After) && r2After > 0.90
                             && r2After < 0.995 && std::abs(r2After - r2Before) > 0.01,
                     "a: expected updated R^2 after Y[0]=250.0, got text="
                             << box2->text().toStdString());
        }

        for (int r = 0; r < nRows; ++r) {
            CHECK215(std::abs(t2->cell(r, 0) - expectedX[size_t(r)]) < 1e-9
                             && std::abs(t2->cell(r, 1) - expectedY[size_t(r)]) < 1e-9,
                     "a: T_FitLive raw data mutated after set_cell at row " << r);
        }

        assertGraphHealthy215(rpc2, ml2, graphName, "a-after-mutate");

        // Manual app.recalculate() must NOT overwrite T_FitLive raw X/Y data!
        const QJsonObject recalcResp =
                rpc2.call(QStringLiteral("app.recalculate"), QJsonObject{});
        CHECK215(!recalcResp.contains(QStringLiteral("error")),
                 "a: app.recalculate failed: " << compact215(recalcResp));
        pump215(50);

        for (int r = 0; r < nRows; ++r) {
            CHECK215(std::abs(t2->cell(r, 0) - expectedX[size_t(r)]) < 1e-9
                             && std::abs(t2->cell(r, 1) - expectedY[size_t(r)]) < 1e-9,
                     "a: app.recalculate() corrupted T_FitLive row " << r
                             << " (got X=" << t2->cell(r, 0) << ", Y=" << t2->cell(r, 1)
                             << ", expected Y=" << expectedY[size_t(r)] << ")");
        }
        CHECK215(g2->curves() == 6 && g2->shadedBandCount() == 2,
                 "a: curve/band count changed after app.recalculate()");
        assertGraphHealthy215(rpc2, ml2, graphName, "a-after-recalc");
    }
}

void run215bExactLookupAndGuards()
{
    QTemporaryDir tmpDir;
    CHECK215(tmpDir.isValid(), "b: temp dir");

    // 1. Self-aliasing XML (resultTable == srcTable), missing prefix-matching resultTable,
    //    and graphless worksheet link with missing prefix-matching resultTable
    const QString tamperedPath = tmpDir.filePath(QStringLiteral("tampered_links.sciprj"));
    {
        AppGuard215 app(new ApplicationWindow());
        Table *t = app.win->newTable(QStringLiteral("T_Pref"), 8, 2);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < 8; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 2.0 * double(r + 1) + 1.0);
        }
        MultiLayer *ml = app.win->multilayerPlot(
                t, QStringList{ QStringLiteral("T_Pref_Y") }, Graph::Scatter, 0, 7,
                QStringLiteral("T_Pref_X"));
        CHECK215(ml && ml->activeGraph(), "b: setup failed");
        if (!ml || !ml->activeGraph())
            return;
        Graph *g = ml->activeGraph();
        RecalcManager *rm = RecalcManager::instance(app.win);
        // registerLink must reject self-aliasing resultTable == srcTable
        const int selfId = rm->registerLink(app.win, g, t, QStringLiteral("T_Pref_Y"), QString(),
                                            RecalcManager::OpLinearFit, QVariantMap(), t,
                                            RecalcManager::Auto);
        CHECK215(selfId > 0 && rm->linkResultTable(selfId) == nullptr,
                 "b: registerLink allowed resultTable == srcTable");
        const int wsSelfId = rm->registerLink(app.win, nullptr, t, QStringLiteral("X:Y"),
                                              QString(), RecalcManager::OpLinearFit, QVariantMap(),
                                              t, RecalcManager::Auto);
        CHECK215(wsSelfId < 0, "b: registerLink allowed graphless resultTable == srcTable");

        // Save project and inject tampered XML:
        // - Graph link with resultTable="T_Pref" (self-alias)
        // - Graphless worksheet link with resultTable="T_Pref_MissingFit" (prefix match!)
        QString xmlText = QString::fromUtf8(app.win->saveProjectToByteArray());
        CHECK215(!xmlText.isEmpty(), "b: saveProjectToByteArray empty");

        xmlText.replace(QStringLiteral("resultTable=&quot;&quot;"),
                        QStringLiteral("resultTable=&quot;T_Pref&quot;"));
        const QString wsTag = QStringLiteral(
                "<ToriWorksheetRecalcLinks>\t<RecalcLinks version=\"1\">"
                "<Link op=\"0\" mode=\"0\" srcTable=\"T_Pref\" srcCurve=\"X:Y\" "
                "outCurve=\"\" desiredOut=\"\" resultTable=\"T_Pref_MissingFit\" dirty=\"0\">"
                "<Params>{\"xCol\":\"X\",\"yCol\":\"Y\"}</Params></Link></RecalcLinks>\n");
        xmlText.replace(QStringLiteral("<multiLayer>"), wsTag + QStringLiteral("<multiLayer>"));
        QFile fOut(tamperedPath);
        CHECK215(fOut.open(QIODevice::WriteOnly), "b: write tampered_links");
        fOut.write(xmlText.toUtf8());
        fOut.close();
    }

    {
        AppGuard215 app2(new ApplicationWindow());
        CHECK215(app2.win->setUiStyleByName(QStringLiteral("origin"), false),
                 "a: app2 setUiStyleByName('origin') failed");
        PythonAutomationServer srv2(app2.win);
        Rpc215 rpc2{ &srv2 };
        const QJsonObject openResp = rpc2.call(
                QStringLiteral("app.open_project"),
                QJsonObject{ { QStringLiteral("path"), tamperedPath } });
        CHECK215(!openResp.contains(QStringLiteral("error")),
                 "b: open tampered_links failed: " << compact215(openResp));
        pump215(40);

        Table *t2 = findExactTable215(app2.win, QStringLiteral("T_Pref"));
        CHECK215(t2 != nullptr, "b: T_Pref missing");
        if (!t2)
            return;
        RecalcManager *rm2 = RecalcManager::instance(app2.win);
        CHECK215(rm2->linkIds(nullptr).isEmpty(),
                 "b: graphless link with missing prefix-matching resultTable should be dropped");
        CHECK215(rm2->activeLinkCount() == 1, "b: expected 1 graph link");
        MultiLayer *ml2 = nullptr;
        for (MyWidget *mw : app2.win->windowsList()) {
            if (mw && mw->inherits("MultiLayer"))
                ml2 = static_cast<MultiLayer *>(mw);
        }
        Graph *g2 = ml2 ? ml2->activeGraph() : nullptr;
        CHECK215(g2 != nullptr, "b: Graph missing");
        if (g2) {
            const QVector<int> gIds = rm2->linkIds(g2);
            CHECK215(gIds.size() == 1 && rm2->linkResultTable(gIds.first()) == nullptr,
                     "b: self-aliased resultTable must resolve to nullptr");
        }
        t2->setCell(0, 1, 15.0);
        pump215(40);
        rm2->recalculateAll();
        pump215(40);
        CHECK215(std::abs(t2->cell(0, 0) - 1.0) < 1e-9 && std::abs(t2->cell(0, 1) - 15.0) < 1e-9
                         && std::abs(t2->cell(1, 1) - 5.0) < 1e-9,
                 "b: T_Pref raw values corrupted after setCell + recalculateAll");
    }

    // 2. appendProject of graph-only project (with omitted T_FitAppend_Fit1) onto project
    //    that already has T_FitAppend -> renamed table binds cleanly, omitted resultTable stays null
    const QString appendPath = tmpDir.filePath(QStringLiteral("append_ole.sciprj"));
    {
        AppGuard215 appB(new ApplicationWindow());
        Table *tb = appB.win->newTable(QStringLiteral("T_FitAppend"), 6, 2);
        tb->setColName(0, QStringLiteral("X"));
        tb->setColName(1, QStringLiteral("Y"));
        tb->setColPlotDesignation(0, SciDAVis::X);
        tb->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < 6; ++r) {
            tb->setCell(r, 0, double(r + 1));
            tb->setCell(r, 1, 3.0 * double(r + 1) + 2.0);
        }
        MultiLayer *mlB = appB.win->multilayerPlot(
                tb, QStringList{ QStringLiteral("T_FitAppend_Y") }, Graph::Scatter, 0, 5,
                QStringLiteral("T_FitAppend_X"));
        Graph *gB = mlB ? mlB->activeGraph() : nullptr;
        CHECK215(gB != nullptr, "b-append: setup failed");
        if (!gB)
            return;
        RecalcManager *rmB = RecalcManager::instance(appB.win);
        Table *resB = RecalcManager::writeFitResultSheet(
                appB.win, tb, QStringLiteral("FitLinear"), QStringLiteral("T_FitAppend_Y"),
                QStringList{ QStringLiteral("A"), QStringLiteral("B") }, { 2.0, 3.0 },
                { 0.0, 0.0 }, 1.0, 0.0, 4, 0.0);
        CHECK215(resB != nullptr, "b-append: result sheet failed");
        rmB->registerLink(appB.win, gB, tb, QStringLiteral("T_FitAppend_Y"), QString(),
                          RecalcManager::OpLinearFit, QVariantMap(), resB, RecalcManager::Auto);
        pump215(40);
        const QByteArray graphBytes = SciDAVisOle::buildEmbeddedProjectBytes(
                appB.win, mlB, SciDAVisOle::EmbedScope::GraphOnly, nullptr);
        CHECK215(!graphBytes.isEmpty(), "b-append: buildEmbeddedProjectBytes failed");
        QFile fAp(appendPath);
        CHECK215(fAp.open(QIODevice::WriteOnly), "b-append: write appendPath");
        fAp.write(graphBytes);
        fAp.close();
    }

    {
        AppGuard215 appA(new ApplicationWindow());
        Table *ta = appA.win->newTable(QStringLiteral("T_FitAppend"), 4, 2);
        for (int r = 0; r < 4; ++r) {
            ta->setCell(r, 0, double(r + 10));
            ta->setCell(r, 1, double(r + 100));
        }
        appA.win->appendProject(appendPath);
        pump215(45);

        Table *appendedTbl = nullptr;
        for (MyWidget *mw : appA.win->windowsList()) {
            if (mw && mw->inherits("Table") && mw != ta
                && mw->name().startsWith(QStringLiteral("T_FitAppend"))) {
                appendedTbl = static_cast<Table *>(mw);
            }
        }
        MultiLayer *mlA = nullptr;
        for (MyWidget *mw : appA.win->windowsList()) {
            if (mw && mw->inherits("MultiLayer"))
                mlA = static_cast<MultiLayer *>(mw);
        }
        Graph *gA = mlA ? mlA->activeGraph() : nullptr;
        CHECK215(appendedTbl && gA, "b-append: appended table or graph missing");
        if (appendedTbl && gA) {
            RecalcManager *rmA = RecalcManager::instance(appA.win);
            const QVector<int> idsA = rmA->linkIds(gA);
            CHECK215(idsA.size() == 1 && rmA->linkResultTable(idsA.first()) == nullptr,
                     "b-append: omitted resultTable must stay nullptr after appendProject");
            appendedTbl->setCell(0, 1, 99.0);
            pump215(40);
            rmA->recalculateAll();
            pump215(40);
            CHECK215(std::abs(appendedTbl->cell(0, 0) - 1.0) < 1e-9
                             && std::abs(appendedTbl->cell(0, 1) - 99.0) < 1e-9
                             && std::abs(ta->cell(0, 1) - 100.0) < 1e-9,
                     "b-append: raw table data corrupted after append + recalculateAll");
        }
    }
}

} // namespace

int runSuite215OleGraphScopeReloadRecalc(ApplicationWindow * /*mw*/)
{
    g215Failures = 0;
    run215aOleGraphScopeReloadRecalc();
    run215bExactLookupAndGuards();
    return g215Failures == 0 ? 0 : 1;
}

/***************************************************************************
    File                 : ole_test_suites_219.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 219 (R26 fixes):
                           219a (P1): FitDialog ExpDec1 + 95% CI & PI bands
                                 -> .sciprj save -> fresh reload -> mutate Y[0]
                                 -> recalculate() -> legend keeps ONLY Y and
                                 1 solid-line fit curve entry (no 3 duplicate
                                 band swatches), all band curves have
                                 QwtPlotItem::Legend == false, 6 curves + 2
                                 shaded bands intact, graph.inspect() healthy
                                 and LayoutLint clean.
                           219b (P2): --lang=en cold-start initial worksheet
                                 named "Table1" (not "ワークシート1") in
                                 torigraph UI style when host default is JA.
                           219c (P2): FitDialog FitPage tableNamesBox fits
                                 18+ char table names (ExpBook_DecaySheet)
                                 with zero gui.ui_lint problems.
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
#include <QComboBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFontMetrics>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyleOptionComboBox>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <string>

namespace {

int g219Failures = 0;

#define CHECK219(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 219" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g219Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump219(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppGuard219
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppGuard219(ApplicationWindow *w, bool ja, bool autoInitLayout = true)
        : win(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (win) {
            win->setHeadlessMode(true);
            win->setAttribute(Qt::WA_DontShowOnScreen, true);
            if (autoInitLayout) {
                win->applyUserSettings();
                if (ja)
                    win->switchToJapanese();
                else
                    win->switchToEnglish();
                win->setUiStyleByName(QStringLiteral("torigraph"), false);
                win->confirmCloseTable = false;
                win->confirmCloseMatrix = false;
                win->confirmClosePlot2D = false;
                win->confirmClosePlot3D = false;
                win->confirmCloseFolder = false;
                win->confirmCloseNotes = false;
                win->resize(1280, 860);
                win->show();
                QApplication::setActiveWindow(win);
                pump219(35);
            }
        }
    }
    ~AppGuard219()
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
    AppGuard219(const AppGuard219 &) = delete;
    AppGuard219 &operator=(const AppGuard219 &) = delete;
};

struct Rpc219
{
    PythonAutomationServer *srv = nullptr;
    int id = 21900;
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

std::string compact219(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

MultiLayer *findMultiLayer219(ApplicationWindow *win, const QString &name)
{
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw);
    }
    return nullptr;
}

Table *findTable219(ApplicationWindow *win, const QString &name)
{
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("Table"))
            return static_cast<Table *>(mw);
    }
    return nullptr;
}

bool isBandCurveTitle219(const QString &t)
{
    return t.endsWith(QLatin1String("_PredUpper")) || t.endsWith(QLatin1String("_PredLower"))
            || t.endsWith(QLatin1String("_ConfUpper")) || t.endsWith(QLatin1String("_ConfLower"));
}

void verifyLegendAndBands219(Graph *g, const QString &expectedFitLabel, const char *stageTag)
{
    CHECK219(g != nullptr, stageTag << ": null graph");
    if (!g)
        return;

    CHECK219(g->curves() == 6 && g->shadedBandCount() == 2,
             stageTag << ": expected 6 curves / 2 shaded bands, got " << g->curves() << "/"
                      << g->shadedBandCount());

    int bandCount = 0;
    int primaryFitIdx = -1;
    for (int ci = 0; ci < g->curves(); ++ci) {
        QwtPlotCurve *c = g->curve(ci);
        CHECK219(c != nullptr, stageTag << ": null curve at " << ci);
        if (!c)
            continue;
        const QString title = c->title().text();
        if (isBandCurveTitle219(title)) {
            ++bandCount;
            CHECK219(!c->testItemAttribute(QwtPlotItem::Legend),
                     stageTag << ": band curve '" << title.toStdString()
                              << "' leaked QwtPlotItem::Legend=true");
        } else if (dynamic_cast<FunctionCurve *>(c) != nullptr) {
            primaryFitIdx = ci;
            CHECK219(c->testItemAttribute(QwtPlotItem::Legend),
                     stageTag << ": primary fit curve '" << title.toStdString()
                              << "' lost QwtPlotItem::Legend=true");
            CHECK219(c->pen().style() == Qt::SolidLine,
                     stageTag << ": primary fit curve pen style is not SolidLine");
        }
    }
    CHECK219(bandCount == 4, stageTag << ": expected 4 band curves, got " << bandCount);
    CHECK219(primaryFitIdx == 1,
             stageTag << ": expected primary fit curve at index 1, got " << primaryFitIdx);

    Legend *leg = g->legend();
    CHECK219(leg != nullptr, stageTag << ": missing graph legend");
    if (!leg)
        return;

    const QString rawLeg = leg->text();
    const QStringList lines = rawLeg.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    CHECK219(lines.size() == 2,
             stageTag << ": expected exactly 2 legend lines, got " << lines.size() << " -> ["
                      << rawLeg.toStdString() << "]");
    if (lines.size() == 2) {
        static const QRegularExpression kTokRx(
                QStringLiteral(R"(^(?:\\c\{(\d+)\}|\\l\((\d+)\))(.*)$)"));
        const QRegularExpressionMatch m0 = kTokRx.match(lines[0]);
        const QRegularExpressionMatch m1 = kTokRx.match(lines[1]);
        CHECK219(m0.hasMatch() && m1.hasMatch(),
                 stageTag << ": malformed legend lines: " << rawLeg.toStdString());
        if (m0.hasMatch() && m1.hasMatch()) {
            const int idx0 =
                    (!m0.captured(1).isEmpty() ? m0.captured(1) : m0.captured(2)).toInt();
            const int idx1 =
                    (!m1.captured(1).isEmpty() ? m1.captured(1) : m1.captured(2)).toInt();
            CHECK219(idx0 == 1, stageTag << ": line 0 should reference curve 1, got " << idx0);
            CHECK219(idx1 == primaryFitIdx + 1,
                     stageTag << ": line 1 should reference primary fit curve "
                              << (primaryFitIdx + 1) << ", got " << idx1 << " (text='"
                              << rawLeg.toStdString() << "')");
            const QString fitLbl = m1.captured(3).trimmed();
            CHECK219(fitLbl == expectedFitLabel,
                     stageTag << ": expected fit legend label '" << expectedFitLabel.toStdString()
                              << "', got '" << fitLbl.toStdString() << "'");
            QwtPlotCurve *legCurve1 = g->curve(idx1 - 1);
            CHECK219(legCurve1 != nullptr && !isBandCurveTitle219(legCurve1->title().text())
                             && legCurve1->pen().style() == Qt::SolidLine,
                     stageTag << ": legend line 1 points to wrong curve '"
                              << (legCurve1 ? legCurve1->title().text().toStdString() : "null")
                              << "'");
        }
    }

    // Reconstructed legendText() must also only include the 2 non-band curves.
    const QStringList autoLines =
            g->legendText().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    CHECK219(autoLines.size() == 2,
             stageTag << ": Graph::legendText() expected 2 lines, got " << autoLines.size()
                      << " -> [" << g->legendText().toStdString() << "]");
}

void run219aFitLegendReloadRecalc()
{
    QTemporaryDir tmpDir;
    CHECK219(tmpDir.isValid(), "a: temp dir");
    const QString prjPath = tmpDir.filePath(QStringLiteral("suite219a_expdec1_cipi.sciprj"));

    QString mlName;
    QString expectedFitLabel;

    {
        AppGuard219 app(new ApplicationWindow(), true);
        PythonAutomationServer srv(app.win);
        Rpc219 rpc{ &srv };

        const QString tblName = QStringLiteral("ExpBook_DecaySheet");
        const int nRows = 20;
        Table *t = app.win->newTable(tblName, nRows, 2);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < nRows; ++r) {
            const double x = double(r) * 0.5;
            const double y = 1.2 + 8.5 * std::exp(-x / 3.2) + ((r % 2 == 0) ? 0.15 : -0.15);
            t->setCell(r, 0, x);
            t->setCell(r, 1, y);
        }

        const QString srcTitle = tblName + QStringLiteral("_Y");
        MultiLayer *ml = app.win->multilayerPlot(t, QStringList{ srcTitle }, Graph::LineSymbols, 0,
                                                 nRows - 1, tblName + QStringLiteral("_X"));
        CHECK219(ml && ml->activeGraph(), "a: failed to create LineSymbols plot");
        if (!ml || !ml->activeGraph())
            return;
        ml->show();
        pump219(45);

        Graph *g = ml->activeGraph();
        mlName = ml->objectName();

        FitDialog dlg(app.win);
        dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
        dlg.setGraph(g);
        CHECK219(dlg.jumpToModel(QStringLiteral("ExpDec1")), "a: jumpToModel(ExpDec1) failed");
        dlg.showFitPage();
        if (auto *cbConf = dlg.findChild<QCheckBox *>(QStringLiteral("fitConfBandCheck")))
            cbConf->setChecked(true);
        if (auto *cbPred = dlg.findChild<QCheckBox *>(QStringLiteral("fitPredBandCheck")))
            cbPred->setChecked(true);
        if (auto *btnGuess = dlg.findChild<QPushButton *>(QStringLiteral("fitAutoGuessButton")))
            btnGuess->click();
        if (auto *btnOk = dlg.findChild<QPushButton *>(QStringLiteral("fitConvergeButton")))
            btnOk->click();
        dlg.close();
        pump219(50);

        CHECK219(g->curves() == 6 && g->shadedBandCount() == 2,
                 "a: pre-save expected 6 curves / 2 bands");
        if (Legend *leg = g->legend()) {
            const QStringList lns = leg->text().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            if (lns.size() >= 2) {
                static const QRegularExpression rx(QStringLiteral(R"(^(?:\\c\{\d+\}|\\l\(\d+\)))"));
                expectedFitLabel = lns[1];
                expectedFitLabel.remove(rx);
                expectedFitLabel = expectedFitLabel.trimmed();
            }
        }
        CHECK219(!expectedFitLabel.isEmpty(), "a: pre-save fit legend label missing");
        verifyLegendAndBands219(g, expectedFitLabel, "a-pre-save");

        const QJsonObject saveResp = rpc.call(QStringLiteral("app.save_project"),
                                              QJsonObject{ { QStringLiteral("path"), prjPath } });
        CHECK219(!saveResp.contains(QStringLiteral("error")),
                 "a: save_project failed: " << compact219(saveResp));
    }

    {
        AppGuard219 app2(new ApplicationWindow(), true);
        PythonAutomationServer srv2(app2.win);
        Rpc219 rpc2{ &srv2 };

        const QJsonObject openResp = rpc2.call(QStringLiteral("app.open_project"),
                                               QJsonObject{ { QStringLiteral("path"), prjPath } });
        CHECK219(!openResp.contains(QStringLiteral("error")),
                 "a: open_project failed: " << compact219(openResp));
        pump219(45);

        MultiLayer *ml2 = findMultiLayer219(app2.win, mlName);
        Table *t2 = findTable219(app2.win, QStringLiteral("ExpBook_DecaySheet"));
        CHECK219(ml2 && ml2->activeGraph() && t2, "a: reloaded graph/table missing");
        if (!ml2 || !ml2->activeGraph() || !t2)
            return;

        Graph *g2 = ml2->activeGraph();
        verifyLegendAndBands219(g2, expectedFitLabel, "a-post-reload");

        // Mutate source Y[0] and trigger recalculate() twice (covering both live auto-recalc
        // and explicit recalculateAll()).
        t2->setCell(0, 1, 14.5);
        pump219(60);
        verifyLegendAndBands219(g2, expectedFitLabel, "a-post-mutate-1");

        t2->setCell(0, 1, 16.0);
        RecalcManager::instance(app2.win)->recalculateAll();
        pump219(60);
        verifyLegendAndBands219(g2, expectedFitLabel, "a-post-mutate-2");

        const QJsonObject insp = rpc2.call(QStringLiteral("graph.inspect"),
                                           QJsonObject{ { QStringLiteral("graph"), mlName } })
                                         .value(QStringLiteral("result"))
                                         .toObject();
        CHECK219(insp.value(QStringLiteral("healthy")).toBool(false),
                 "a: graph.inspect healthy=false: " << compact219(insp));

        const LayoutLint::Report lint = LayoutLint::check(ml2);
        CHECK219(lint.isClean(),
                 "a: LayoutLint not clean: "
                         << lint.logLines().join(QStringLiteral(" | ")).toStdString());
    }
}

void run219bLangEnColdStartTableName()
{
    // Simulate main.cpp startup order: applyUserSettings (defaults to JA on JA Windows) ->
    // switchToLanguage("en") before applyUserSettings/setUiStyleByName("torigraph")/newTable().
    {
        AppGuard219 app(new ApplicationWindow(), false, false);
        ApplicationWindow *mw = app.win;
        CHECK219(mw != nullptr, "b: null ApplicationWindow");
        if (!mw)
            return;
        mw->switchToJapanese();
        mw->switchToLanguage(QStringLiteral("en"));
        mw->applyUserSettings();
        mw->setUiStyleByName(QStringLiteral("torigraph"), false);
        Table *t = mw->newTable();
        CHECK219(t != nullptr && t->name() == QLatin1String("Table1"),
                 "b: expected cold-start EN torigraph table 'Table1', got '"
                         << (t ? t->name().toStdString() : "null") << "'");
    }

    // Also verify JA cold start still produces "ワークシート1" in torigraph style.
    {
        AppGuard219 app(new ApplicationWindow(), false, false);
        ApplicationWindow *mw = app.win;
        if (!mw)
            return;
        mw->switchToLanguage(QStringLiteral("ja"));
        mw->applyUserSettings();
        mw->setUiStyleByName(QStringLiteral("torigraph"), false);
        Table *t = mw->newTable();
        CHECK219(t != nullptr && t->name() == QString::fromUtf8("ワークシート1"),
                 "b: expected cold-start JA torigraph table 'ワークシート1', got '"
                         << (t ? t->name().toStdString() : "null") << "'");
    }
}

void run219cFitDialogLongTableNameUiLint()
{
    for (int langIdx = 0; langIdx < 2; ++langIdx) {
        const bool ja = (langIdx == 0);
        AppGuard219 app(new ApplicationWindow(), ja);
        PythonAutomationServer srv(app.win);
        Rpc219 rpc{ &srv };

        const QString tblName = QStringLiteral("ExpBook_DecaySheet");
        Table *t = app.win->newTable(tblName, 12, 3);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Y"));
        t->setColName(2, QStringLiteral("YErr"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::yErr);
        for (int r = 0; r < 12; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 5.0 * std::exp(-double(r) / 4.0));
            t->setCell(r, 2, 0.1);
        }

        MultiLayer *ml = app.win->multilayerPlot(t, QStringList{ tblName + QStringLiteral("_Y") },
                                                 Graph::LineSymbols, 0, 11,
                                                 tblName + QStringLiteral("_X"));
        CHECK219(ml && ml->activeGraph(), "c: failed to create plot");
        if (!ml || !ml->activeGraph())
            continue;
        ml->show();
        pump219(35);

        FitDialog dlg(app.win);
        dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
        dlg.setGraph(ml->activeGraph());
        QList<MyWidget *> *srcList = new QList<MyWidget *>();
        srcList->append(t);
        dlg.setSrcTables(srcList);
        dlg.jumpToModel(QStringLiteral("ExpDec1"));
        dlg.showFitPage();
        dlg.show();
        pump219(45);

        if (auto *errSrc = dlg.findChild<QComboBox *>(QStringLiteral("fitYErrorSourceBox")))
            errSrc->setCurrentIndex(3); // Instrumental (Arbitrary Column) -> enables tableNamesBox
        pump219(35);

        QComboBox *tblCombo = dlg.findChild<QComboBox *>(QStringLiteral("fitErrorTableBox"));
        CHECK219(tblCombo != nullptr && tblCombo->currentText() == tblName,
                 "c: fitErrorTableBox missing or unexpected text");
        if (tblCombo) {
            QStyleOptionComboBox opt;
            opt.initFrom(tblCombo);
            const QRect editRect = tblCombo->style()->subControlRect(
                    QStyle::CC_ComboBox, &opt, QStyle::SC_ComboBoxEditField, tblCombo);
            const int availW = editRect.isValid() ? editRect.width() - 4 : tblCombo->width() - 24;
            const int textW = tblCombo->fontMetrics().horizontalAdvance(tblCombo->currentText());
            CHECK219(textW <= availW + 3,
                     "c: tableNamesBox clipped '" << tblCombo->currentText().toStdString()
                                                  << "' (" << textW << "px > " << availW
                                                  << "px, ja=" << ja << ")");
        }

        const QJsonObject lintResp = rpc.call(
                QStringLiteral("gui.ui_lint"),
                QJsonObject{ { QStringLiteral("window"), QStringLiteral("FitDialog") } });
        const QJsonObject res = lintResp.value(QStringLiteral("result")).toObject();
        const QJsonArray problems = res.value(QStringLiteral("problems")).toArray();
        CHECK219(problems.isEmpty(),
                 "c: gui.ui_lint(FitDialog) ja=" << ja << " reported problems: "
                                                << compact219(res));
        dlg.close();
        pump219(25);
    }
}

} // namespace

int runSuite219FitLegendLangAndUiFixes(ApplicationWindow * /*mw*/)
{
    g219Failures = 0;
    run219aFitLegendReloadRecalc();
    run219bLangEnColdStartTableName();
    run219cFitDialogLongTableNameUiLint();
    if (g219Failures == 0) {
        std::cout << "[PASS] 219: FitDialog CI/PI legend reload+recalc, --lang=en cold-start "
                     "Table1, and FitDialog tableNamesBox UI lint passed"
                  << std::endl;
    }
    return g219Failures;
}

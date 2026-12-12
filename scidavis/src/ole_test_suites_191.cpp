/***************************************************************************
    File                 : ole_test_suites_191.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 191:
                           - Chained cross-table formula + <ToriWorksheetRecalcLinks>
                             + downstream <ToriRecalcLinks> auto-recalc (#601)
                           - openTable / openMatrix failure rejection on crafted
                             bounds-violating .sciprj files with KeepMe rollback and
                             append=True failure (#603)
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Folder.h"
#include "Graph.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "PlotCurve.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "core/column/Column.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QXmlStreamWriter>

#include <cmath>
#include <functional>
#include <iostream>
#include <vector>

namespace {

int g191Failures = 0;

#define CHECK191(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 191" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g191Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump191(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool waitFor191(const std::function<bool()> &pred, int timeoutMs = 5000)
{
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < timeoutMs * kTestTimingScale)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
    return pred();
}

struct AppWinGuard191
{
    ApplicationWindow *w = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppWinGuard191(ApplicationWindow *ptr)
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
            pump191(25);
        }
    }
    ~AppWinGuard191()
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

bool near191(double a, double b, double tol = 1e-6)
{
    return std::isfinite(a) && std::isfinite(b)
            && std::abs(a - b) <= tol * std::max(1.0, std::max(std::abs(a), std::abs(b)));
}

double findFitParamValue191(Table *sheet, const QString &paramName)
{
    if (!sheet || !sheet->column(0) || !sheet->column(1))
        return std::numeric_limits<double>::quiet_NaN();
    for (int r = 0; r < sheet->numRows(); ++r) {
        if (sheet->column(0)->textAt(r).trimmed() == paramName)
            return sheet->column(1)->valueAt(r);
    }
    return std::numeric_limits<double>::quiet_NaN();
}

QByteArray makeRpcLine191(int id, const QString &method, const QJsonObject &params = QJsonObject())
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = id;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return QJsonDocument(req).toJson(QJsonDocument::Compact) + "\n";
}

QJsonObject callRpc191(QLocalSocket &sock, int id, const QString &method,
                       const QJsonObject &params = QJsonObject(), int timeoutMs = 5000)
{
    sock.write(makeRpcLine191(id, method, params));
    sock.flush();
    if (!waitFor191([&sock]() { return sock.canReadLine(); }, timeoutMs))
        return QJsonObject();
    return QJsonDocument::fromJson(sock.readLine().trimmed()).object();
}

QString withAttr191(QString xml, const QString &attr, const QString &val)
{
    const QRegularExpression rx(QStringLiteral("%1=\"[^\"]*\"").arg(attr));
    xml.replace(rx, QStringLiteral("%1=\"%2\"").arg(attr, val));
    return xml;
}

bool hasLoadingTempWindow191(ApplicationWindow *app)
{
    if (!app)
        return false;
    auto isTempName = [](const QString &nm) {
        return nm.startsWith(QLatin1String("__loading_table_"))
                || nm.startsWith(QLatin1String("__loading_matrix_"));
    };
    for (MyWidget *mw : app->windowsList()) {
        if (mw && isTempName(mw->name()))
            return true;
    }
    for (MyWidget *hw : app->hiddenWindows) {
        if (hw && isTempName(hw->name()))
            return true;
    }
    return false;
}

} // namespace

int runSuite191RecalcChainAndProjectLoadFailure(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 191: Recalc Chain (#601) & openTable/openMatrix Failure (#603) ===\n";
    g191Failures = 0;

    // -------------------------------------------------------------------------
    // 191a: Cross-table formula + <ToriWorksheetRecalcLinks> + <ToriRecalcLinks>
    //       auto-recalc chain (#601)
    // -------------------------------------------------------------------------
    {
        QTemporaryDir tmpDir;
        CHECK191(tmpDir.isValid(), "a: temp dir creation failed");
        const QString prjPath = tmpDir.filePath(QStringLiteral("recalc_chain_191.sciprj"));

        {
            AppWinGuard191 w(new ApplicationWindow());
            RecalcManager *rm = RecalcManager::instance(w);
            CHECK191(rm != nullptr, "a: RecalcManager null");
            rm->setRecalcMode(RecalcManager::Auto);

            // T1(X, Y): Y = 2*X + 2 -> [2, 4, 6, 8, 10]
            Table *t1 = w->newTable(QStringLiteral("T1"), 5, 2);
            t1->setColName(0, QStringLiteral("X"));
            t1->setColName(1, QStringLiteral("Y"));
            t1->setColPlotDesignation(0, SciDAVis::X);
            t1->setColPlotDesignation(1, SciDAVis::Y);
            for (int r = 0; r < 5; ++r) {
                t1->setCell(r, 0, double(r));
                t1->setCell(r, 1, 2.0 * r + 2.0);
            }

            // T2(X = tablecol("T1","X"), Y = tablecol("T1","Y")*3 + 1) -> [7, 13, 19, 25, 31]
            Table *t2 = w->newTable(QStringLiteral("T2"), 5, 2);
            t2->setColName(0, QStringLiteral("X"));
            t2->setColName(1, QStringLiteral("Y"));
            t2->setColPlotDesignation(0, SciDAVis::X);
            t2->setColPlotDesignation(1, SciDAVis::Y);
            t2->setAutoRecalcFormulas(true);
            t2->setCommand(0, QStringLiteral("tablecol(\"T1\",\"X\")"));
            t2->setCommand(1, QStringLiteral("tablecol(\"T1\",\"Y\")*3 + 1"));
            CHECK191(t2->recalculate(0, false) && t2->recalculate(1, false),
                     "a: initial T2 cross-table formula evaluation failed");
            CHECK191(near191(t2->cell(0, 1), 7.0) && near191(t2->cell(4, 1), 31.0),
                     "a: unexpected initial T2.Y values");

            // Graph G2 plotting T2_Y with Auto <ToriRecalcLinks> -> FitResG
            MultiLayer *ml2 = w->multilayerPlot(t2, QStringList() << t2->colName(1), Graph::Scatter);
            CHECK191(ml2 && ml2->activeGraph(), "a: G2 creation failed");
            ml2->setName(QStringLiteral("G2"));
            Graph *g2 = ml2->activeGraph();
            Table *fitResG = RecalcManager::writeFitResultSheet(
                    w, t2, QStringLiteral("FitResG"), QStringLiteral("Linear Fit"),
                    { QStringLiteral("Intercept"), QStringLiteral("Slope") },
                    { 7.0, 6.0 }, { 0.0, 0.0 }, 1.0, 0.0, 3, 0.0);
            fitResG->setName(QStringLiteral("FitResG"));
            const int gLinkId = rm->registerLink(
                    w, g2, t2, t2->colName(1), QStringLiteral("FitG2"),
                    RecalcManager::OpLinearFit, QVariantMap(), fitResG, RecalcManager::Auto);
            CHECK191(gLinkId > 0, "a: graph link registration failed");

            // Worksheet link on T1 -> FitResWS
            Table *fitResWS = RecalcManager::writeFitResultSheet(
                    w, t1, QStringLiteral("FitResWS"), QStringLiteral("Linear Fit"),
                    { QStringLiteral("Intercept"), QStringLiteral("Slope") },
                    { 2.0, 2.0 }, { 0.0, 0.0 }, 1.0, 0.0, 3, 0.0);
            fitResWS->setName(QStringLiteral("FitResWS"));
            QVariantMap wsParams;
            wsParams[QStringLiteral("xCol")] = t1->colName(0);
            wsParams[QStringLiteral("yCol")] = t1->colName(1);
            wsParams[QStringLiteral("startRow")] = 0;
            wsParams[QStringLiteral("endRow")] = -1;
            const int wsLinkId = rm->registerLink(
                    w, nullptr, t1, t1->colName(1), QString(),
                    RecalcManager::OpLinearFit, wsParams, fitResWS, RecalcManager::Auto);
            CHECK191(wsLinkId > 0, "a: worksheet link registration failed");

            // Downstream TDown referencing FitResWS + worksheet link on TDown -> FitResDown
            Table *tDown = w->newTable(QStringLiteral("TDown"), 2, 2);
            tDown->setColName(0, QStringLiteral("X"));
            tDown->setColName(1, QStringLiteral("Y"));
            tDown->setCell(0, 0, 0.0);
            tDown->setCell(1, 0, 1.0);
            tDown->setAutoRecalcFormulas(true);
            tDown->setCommand(1, QStringLiteral("tablecol(\"FitResWS\", \"B\") * 2"));
            CHECK191(tDown->recalculate(1, false), "a: initial TDown recalc failed");
            Table *fitResDown = RecalcManager::writeFitResultSheet(
                    w, tDown, QStringLiteral("FitResDown"), QStringLiteral("Linear Fit"),
                    { QStringLiteral("Intercept"), QStringLiteral("Slope") },
                    { 4.0, 0.0 }, { 0.0, 0.0 }, 1.0, 0.0, 0, 0.0);
            fitResDown->setName(QStringLiteral("FitResDown"));
            QVariantMap downParams;
            downParams[QStringLiteral("xCol")] = tDown->colName(0);
            downParams[QStringLiteral("yCol")] = tDown->colName(1);
            downParams[QStringLiteral("startRow")] = 0;
            downParams[QStringLiteral("endRow")] = -1;
            const int downLinkId = rm->registerLink(
                    w, nullptr, tDown, tDown->colName(1), QString(),
                    RecalcManager::OpLinearFit, downParams, fitResDown, RecalcManager::Auto);
            CHECK191(downLinkId > 0, "a: downstream worksheet link registration failed");

            // Mutate T1.Y to [7, 12, 17, 22, 27] (slope 5, intercept 7)
            // -> T2.Y becomes [22, 37, 52, 67, 82] (slope 15, intercept 22)
            // WITHOUT calling rm->recalculateAll()!
            QVector<qreal> newY = { 7.0, 12.0, 17.0, 22.0, 27.0 };
            t1->column(1)->replaceValues(0, newY);
            pump191(30);

            CHECK191(near191(t2->cell(0, 1), 22.0) && near191(t2->cell(4, 1), 82.0),
                     "a: T2.Y did not auto-update to [22..82]");
            CHECK191(near191(findFitParamValue191(fitResWS, QStringLiteral("Intercept")), 7.0)
                             && near191(findFitParamValue191(fitResWS, QStringLiteral("Slope")), 5.0),
                     "a: FitResWS did not auto-recalculate (got Intercept="
                             << findFitParamValue191(fitResWS, QStringLiteral("Intercept"))
                             << " Slope=" << findFitParamValue191(fitResWS, QStringLiteral("Slope"))
                             << ")");
            CHECK191(near191(findFitParamValue191(fitResG, QStringLiteral("Intercept")), 22.0)
                             && near191(findFitParamValue191(fitResG, QStringLiteral("Slope")), 15.0),
                     "a: FitResG downstream <ToriRecalcLinks> stayed stale after FitResWS recalc! "
                     "(got Intercept="
                             << findFitParamValue191(fitResG, QStringLiteral("Intercept"))
                             << " Slope=" << findFitParamValue191(fitResG, QStringLiteral("Slope"))
                             << ")");
            // TDown row 0 = FitResWS Intercept*2 = 14, row 1 = FitResWS Slope*2 = 10 -> linear fit: 14 - 4*x
            CHECK191(near191(findFitParamValue191(fitResDown, QStringLiteral("Intercept")), 14.0)
                             && near191(findFitParamValue191(fitResDown, QStringLiteral("Slope")), -4.0),
                     "a: FitResDown did not auto-recalculate via TDown cross-table formula! "
                     "(got Intercept="
                             << findFitParamValue191(fitResDown, QStringLiteral("Intercept"))
                             << " Slope=" << findFitParamValue191(fitResDown, QStringLiteral("Slope"))
                             << ")");

            // Verify curve data on G2 also reflects [22..82]
            QwtPlotCurve *t2Curve = g2->curve(t2->colName(1));
            CHECK191(t2Curve && t2Curve->dataSize() == 5 && near191(t2Curve->y(0), 22.0)
                             && near191(t2Curve->y(4), 82.0),
                     "a: G2 curve data did not update to [22..82]");

            // Save project for .sciprj round-trip test
            CHECK191(w->writeProjectFile(w->projectFolder(), prjPath),
                     "a: writeProjectFile failed");
        }

        // Reopen saved .sciprj and verify both links auto-recalculate on cell edit
        {
            AppWinGuard191 wReopen(new ApplicationWindow());
            CHECK191(wReopen->loadProject(prjPath), "a: reopen loadProject failed");
            Table *t1 = wReopen->table(QStringLiteral("T1"));
            Table *t2 = wReopen->table(QStringLiteral("T2"));
            Table *fitResWS = wReopen->table(QStringLiteral("FitResWS"));
            Table *fitResG = wReopen->table(QStringLiteral("FitResG"));
            Table *fitResDown = wReopen->table(QStringLiteral("FitResDown"));
            CHECK191(t1 && t2 && fitResWS && fitResG && fitResDown,
                     "a: reopened project missing tables");

            // Mutate T1.Y via setCell-style single-cell updates -> Y = 10*x + 1 -> [1, 11, 21, 31, 41]
            // T2.Y = 30*x + 4 -> [4, 34, 64, 94, 124]
            t1->setAutoRecalcFormulas(true);
            for (int r = 0; r < 5; ++r)
                t1->column(1)->setValueAt(r, 10.0 * r + 1.0);
            pump191(30);

            CHECK191(near191(t2->cell(0, 1), 4.0) && near191(t2->cell(4, 1), 124.0),
                     "a: reopened T2.Y did not auto-update");
            CHECK191(near191(findFitParamValue191(fitResWS, QStringLiteral("Intercept")), 1.0)
                             && near191(findFitParamValue191(fitResWS, QStringLiteral("Slope")), 10.0),
                     "a: reopened FitResWS did not auto-recalculate");
            CHECK191(near191(findFitParamValue191(fitResG, QStringLiteral("Intercept")), 4.0)
                             && near191(findFitParamValue191(fitResG, QStringLiteral("Slope")), 30.0),
                     "a: reopened FitResG did not auto-recalculate! "
                     "(got Intercept="
                             << findFitParamValue191(fitResG, QStringLiteral("Intercept"))
                             << " Slope=" << findFitParamValue191(fitResG, QStringLiteral("Slope"))
                             << ")");
            // TDown row 0 = 2.0, row 1 = 20.0 -> Intercept=2, Slope=18
            CHECK191(near191(findFitParamValue191(fitResDown, QStringLiteral("Intercept")), 2.0)
                             && near191(findFitParamValue191(fitResDown, QStringLiteral("Slope")), 18.0),
                     "a: reopened FitResDown did not auto-recalculate");

            // Check Manual downstream mode + recalculateAll():
            // Switch G2 link to Manual, mutate T1.Y -> FitResG stays old and becomes dirty,
            // then recalculateAll() updates it cleanly and clears dirty.
            MultiLayer *ml2 = qobject_cast<MultiLayer *>(wReopen->window(QStringLiteral("G2")));
            Graph *g2 = ml2 ? ml2->activeGraph() : nullptr;
            RecalcManager *rm = RecalcManager::instance(wReopen);
            CHECK191(g2 && rm, "a: G2 or RecalcManager missing on reopen");
            const QVector<int> g2Ids = rm->linkIds(g2);
            CHECK191(!g2Ids.isEmpty(), "a: G2 linkIds empty");
            rm->setLinkRecalcMode(g2Ids.first(), RecalcManager::Manual);

            QVector<qreal> yMan = { 0.0, 1.0, 2.0, 3.0, 4.0 };
            t1->column(1)->replaceValues(0, yMan);
            pump191(20);
            // FitResWS (Auto) updated to Intercept=0, Slope=1; FitResG (Manual) is dirty and kept old [4, 30]
            CHECK191(near191(findFitParamValue191(fitResWS, QStringLiteral("Slope")), 1.0),
                     "a: FitResWS did not update while G2 is Manual");
            CHECK191(rm->hasDirtyLinks(g2)
                             && near191(findFitParamValue191(fitResG, QStringLiteral("Slope")), 30.0),
                     "a: Manual G2 link should be dirty and keep previous Slope=30");
            rm->recalculateAll();
            CHECK191(!rm->hasDirtyLinks(g2)
                             && near191(findFitParamValue191(fitResG, QStringLiteral("Intercept")), 1.0)
                             && near191(findFitParamValue191(fitResG, QStringLiteral("Slope")), 3.0),
                     "a: recalculateAll() did not refresh Manual G2 link to [1, 3]");
        }

        // Cycle bound check: mutual worksheet links TA <-> TB must terminate fast without hanging
        {
            AppWinGuard191 wCyc(new ApplicationWindow());
            RecalcManager *rm = RecalcManager::instance(wCyc);
            rm->setRecalcMode(RecalcManager::Auto);
            Table *ta = wCyc->newTable(QStringLiteral("TA"), 3, 2);
            Table *tb = wCyc->newTable(QStringLiteral("TB"), 3, 2);
            for (int r = 0; r < 3; ++r) {
                ta->setCell(r, 0, double(r));
                ta->setCell(r, 1, double(r + 1));
                tb->setCell(r, 0, double(r));
                tb->setCell(r, 1, double(r + 2));
            }
            QVariantMap pA;
            pA[QStringLiteral("xCol")] = ta->colName(0);
            pA[QStringLiteral("yCol")] = ta->colName(1);
            pA[QStringLiteral("startRow")] = 0;
            pA[QStringLiteral("endRow")] = -1;
            QVariantMap pB;
            pB[QStringLiteral("xCol")] = tb->colName(0);
            pB[QStringLiteral("yCol")] = tb->colName(1);
            pB[QStringLiteral("startRow")] = 0;
            pB[QStringLiteral("endRow")] = -1;
            rm->registerLink(wCyc, nullptr, ta, ta->colName(1), QString(),
                             RecalcManager::OpLinearFit, pA, tb, RecalcManager::Auto);
            rm->registerLink(wCyc, nullptr, tb, tb->colName(1), QString(),
                             RecalcManager::OpLinearFit, pB, ta, RecalcManager::Auto);
            QElapsedTimer cycTimer;
            cycTimer.start();
            ta->setCell(0, 1, 5.0);
            pump191(20);
            CHECK191(cycTimer.elapsed() < 2000 * kTestTimingScale,
                     "a: cyclic link drain took too long: " << cycTimer.elapsed() << " ms");
        }
    }

    // -------------------------------------------------------------------------
    // 191b: openTable / openMatrix failure must fail loadProject/open_project,
    //       clean up __loading_table_*__, preserve KeepMe, and fail append=True (#603)
    // -------------------------------------------------------------------------
    {
        QTemporaryDir tmpDir;
        CHECK191(tmpDir.isValid(), "b: temp dir creation failed");

        // Build base Table XML and Matrix XML
        QString baseTableXml;
        QString baseMatrixXml;
        {
            AppWinGuard191 wBase(new ApplicationWindow());
            Table *t = wBase->newTable(QStringLiteral("Src191"), 3, 2);
            t->setCell(0, 0, 1.0);
            t->setCell(0, 1, 2.0);
            QXmlStreamWriter tw(&baseTableXml);
            t->d_future_table->save(&tw);

            Matrix *m = wBase->newMatrix(QStringLiteral("Mat191"), 2, 2);
            m->setCell(0, 0, 3.0);
            QXmlStreamWriter mw2(&baseMatrixXml);
            m->d_future_matrix->save(&mw2);
        }

        auto makeTableSciprj = [](const QString &xml) -> QByteArray {
            const QByteArray u = xml.toUtf8();
            return QByteArray("SciDAVis 3.0.1 project file formula_log_base=\"10\"\n"
                              "<scripting-lang>\tmuParser\n<windows>\t1\n<table>\n")
                    + QByteArray::number(u.size()) + "\n" + u
                    + "\ngeometry\t0\t0\t400\t300\t\n</table>\n<log>\n</log>\n";
        };
        auto makeMatrixSciprj = [](const QString &xml) -> QByteArray {
            const QByteArray u = xml.toUtf8();
            return QByteArray("SciDAVis 3.0.1 project file formula_log_base=\"10\"\n"
                              "<scripting-lang>\tmuParser\n<windows>\t1\n<matrix>\n")
                    + QByteArray::number(u.size()) + "\n" + u
                    + "\ngeometry\t0\t0\t400\t300\t\n</matrix>\n<log>\n</log>\n";
        };

        auto writeFile = [&](const QString &name, const QByteArray &data) -> QString {
            const QString p = tmpDir.filePath(name);
            QFile f(p);
            CHECK191(f.open(QIODevice::WriteOnly) && f.write(data) == data.size(),
                     "b: write failed for " << name.toStdString());
            return p;
        };

        // 1) rows="67108864" columns="65536"
        const QString pHuge = writeFile(
                QStringLiteral("bad_huge.sciprj"),
                makeTableSciprj(withAttr191(withAttr191(baseTableXml, QStringLiteral("rows"),
                                                        QStringLiteral("67108864")),
                                            QStringLiteral("columns"), QStringLiteral("65536"))));

        // 2) rows="10000" columns="3000" (>25M cells)
        const QString pOver25M = writeFile(
                QStringLiteral("bad_25m.sciprj"),
                makeTableSciprj(withAttr191(withAttr191(baseTableXml, QStringLiteral("rows"),
                                                        QStringLiteral("10000")),
                                            QStringLiteral("columns"), QStringLiteral("3000"))));

        // 3) columns="1" with 5000 <column> elements
        QString xml5000Cols = withAttr191(baseTableXml, QStringLiteral("columns"), QStringLiteral("1"));
        const int colStart = xml5000Cols.indexOf(QStringLiteral("<column "));
        const int colEnd = xml5000Cols.indexOf(QStringLiteral("</column>"), colStart);
        CHECK191(colStart >= 0 && colEnd > colStart, "b: failed to locate <column> element");
        const QString oneColEl = xml5000Cols.mid(colStart, colEnd + 9 - colStart);
        QString extraCols;
        extraCols.reserve(oneColEl.size() * 5000);
        for (int k = 0; k < 4998; ++k)
            extraCols += oneColEl;
        xml5000Cols.insert(colEnd + 9, extraCols);
        const QString p5000Cols = writeFile(QStringLiteral("bad_5000cols.sciprj"),
                                            makeTableSciprj(xml5000Cols));

        // 4) Matrix with rows="10000" columns="3000" (>25M cells)
        const QString pBadMatrix = writeFile(
                QStringLiteral("bad_matrix_25m.sciprj"),
                makeMatrixSciprj(withAttr191(withAttr191(baseMatrixXml, QStringLiteral("rows"),
                                                         QStringLiteral("10000")),
                                             QStringLiteral("columns"), QStringLiteral("3000"))));

        // Direct openProject() check: must return nullptr
        {
            AppWinGuard191 wCheck(new ApplicationWindow());
            for (const QString &badPath : { pHuge, pOver25M, p5000Cols, pBadMatrix }) {
                ApplicationWindow *opened = wCheck->openProject(badPath);
                CHECK191(opened == nullptr,
                         "b: openProject unexpectedly succeeded for " << badPath.toStdString());
                if (opened) {
                    opened->savedProject();
                    opened->setOleEmbeddedMode(true);
                    delete opened;
                }
            }
        }

        // RPC app.open_project check (both append=False and append=True) with KeepMe (3x2)
        {
            AppWinGuard191 wRpc(new ApplicationWindow());
            Table *keepMe = wRpc->newTable(QStringLiteral("KeepMe"), 3, 2);
            keepMe->setCell(0, 0, 10.0);
            keepMe->setCell(1, 0, 20.0);
            keepMe->setCell(2, 0, 30.0);
            keepMe->setCell(0, 1, 100.0);
            keepMe->setCell(1, 1, 200.0);
            keepMe->setCell(2, 1, 300.0);
            wRpc->savedProject();

            PythonAutomationServer srv(wRpc);
            const QString pipeName = QStringLiteral("tg_suite191_%1")
                                             .arg(QCoreApplication::applicationPid());
            CHECK191(srv.startLocalPipe(pipeName), "b: startLocalPipe failed");

            QLocalSocket sock;
            sock.connectToServer(pipeName);
            CHECK191(waitFor191([&sock]() { return sock.state() == QLocalSocket::ConnectedState; }),
                     "b: QLocalSocket connect failed");

            int reqId = 19100;
            for (const QString &badPath : { pHuge, pOver25M, p5000Cols, pBadMatrix }) {
                for (bool appendMode : { false, true }) {
                    QJsonObject params;
                    params[QStringLiteral("path")] = badPath;
                    params[QStringLiteral("confirm")] = false;
                    params[QStringLiteral("append")] = appendMode;

                    QElapsedTimer tRpc;
                    tRpc.start();
                    const QJsonObject resp = callRpc191(sock, ++reqId, QStringLiteral("app.open_project"),
                                                        params);
                    CHECK191(tRpc.elapsed() < 2000 * kTestTimingScale,
                             "b: app.open_project was slow (" << tRpc.elapsed() << " ms) for "
                                                              << badPath.toStdString());
                    CHECK191(resp.contains(QStringLiteral("error"))
                                     && !resp.value(QStringLiteral("result"))
                                                 .toObject()
                                                 .value(QStringLiteral("ok"))
                                                 .toBool(),
                             "b: app.open_project(append=" << appendMode
                                                           << ") returned ok=True for "
                                                           << badPath.toStdString());

                    Table *km = wRpc->table(QStringLiteral("KeepMe"));
                    CHECK191(km != nullptr && km->numRows() == 3 && km->numCols() == 2
                                     && near191(km->cell(0, 0), 10.0)
                                     && near191(km->cell(2, 1), 300.0),
                             "b: KeepMe was destroyed or altered after failed open_project(append="
                                     << appendMode << ") on " << badPath.toStdString());
                    CHECK191(wRpc->windowsList().size() == 1,
                             "b: unexpected window count " << wRpc->windowsList().size()
                                                           << " after failed open_project(append="
                                                           << appendMode << ")");
                    CHECK191(!hasLoadingTempWindow191(wRpc),
                             "b: leftover __loading_table/__loading_matrix window after failed "
                             "open_project(append="
                                     << appendMode << ")");
                    CHECK191(wRpc->projectFolder()->folders().isEmpty(),
                             "b: leftover subfolder after failed open_project(append="
                                     << appendMode << ")");
                }
            }

            sock.abort();
            srv.stop();
            pump191(20);
        }
    }

    if (g191Failures > 0) {
        std::cerr << "[FAIL] Suite 191 failed with " << g191Failures << " error(s)." << std::endl;
        return 1;
    }
    std::cout << "[PASS] Suite 191: Recalc chain (#601) and openTable/openMatrix failure (#603) checks passed.\n";
    return 0;
}

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "BoxCurve.h"
#include "Correlation.h"
#include "CurveMathTools.h"
#include "FFT.h"
#include "FFTFilter.h"
#include "Fit.h"
#include "Graph.h"
#include "GraphStatsAndSurfaceFit.h"
#include "Interpolation.h"
#include "Legend.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "NonLinearFit.h"
#include "OriginStyleUiManager.h"
#include "PiecewiseAndRobustFit.h"
#include "PlotDialog.h"
#include "PolynomialFit.h"
#include "PythonAutomationServer.h"
#include "QwtBarCurve.h"
#include "QwtErrorPlotCurve.h"
#include "QwtHistogram.h"
#include "QwtPieCurve.h"
#include "RenameWindowDialog.h"
#include "SettingsTransfer.h"
#include "SigmoidalFit.h"
#include "SmoothFilter.h"
#include "Spectrogram.h"
#include "Table.h"
#include "core/column/Column.h"
#include "fit_gsl.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QLocale>
#include <QLockFile>
#include <QPainter>
#include <QSettings>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QVector>

#include <qwt_scale_map.h>

#include <cmath>
#include <gsl/gsl_errno.h>
#include <iostream>
#include <limits>
#include <vector>

#define CHECK222(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "Suite 222 FAIL: " << msg << std::endl;                                   \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int runSuite222SwarmDeepAuditRegressions(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    qApp->setProperty("torigraph_noninteractive", true);

    // 222a: Legend::symbolsMaxLineLength() with null d_plot (Legend.cpp:1049) via public rect()
    {
        Legend leg(nullptr);
        leg.setText(QStringLiteral("\\l(1) test"));
        const QRect r = leg.rect();
        Q_UNUSED(r);
        CHECK222(true, "222a: Legend::rect()/symbolsMaxLineLength() must handle nullptr d_plot safely");
    }

    // 222b: SigmoidalFit with NaN initial guess (SigmoidalFit.cpp:85-99)
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *ts = app.newTable(QStringLiteral("SigTbl"), 6, 2);
        for (int r = 0; r < 6; ++r) {
            ts->setCell(r, 0, double(r));
            ts->setCell(r, 1, 1.0 / (1.0 + std::exp(-(r - 2.5))));
        }
        MultiLayer *ml = app.multilayerPlot(ts, QStringList() << ts->colName(1), Graph::Scatter);
        CHECK222(ml && ml->activeGraph() && ml->activeGraph()->curve(0), "222b: Sigmoidal graph created");
        SigmoidalFit sf(&app, ml->activeGraph(), ml->activeGraph()->curve(0)->title().text());
        double init[4] = { 1.0, 2.0, 0.0, std::numeric_limits<double>::quiet_NaN() };
        sf.setInitialGuesses(init);
        sf.fit();
        CHECK222(true, "222b: SigmoidalFit handled NaN dx guess safely");
    }

    // 222c: ProjectIO OOB read (openBoxDiagram), Histogram null deref, AxisFormula OOB write
    {
        QTemporaryDir td;
        CHECK222(td.isValid(), "222c: temp dir failed");
        const QString prjPath = td.filePath(QStringLiteral("bad_box_hist_axis.sciprj"));
        {
            QFile f(prjPath);
            CHECK222(f.open(QIODevice::WriteOnly | QIODevice::Text), "222c: create sciprj");
            f.write(
                "SciDAVis 3.0.1 project file\n"
                "<table>\nTable1\t2\t2\n"
                "header\tX[X]\tY[Y]\n"
                "ColWidth\t100\t100\n"
                "<com>\n</com>\n"
                "<col>\n"
                "0\t1\n1\t2\n"
                "</col>\n"
                "</table>\n"
                "<multiLayer>\nGraph1\t1\t1\t0\t0\n"
                "<graph>\n"
                "ggeometry\t0\t0\t400\t300\n"
                "PlotType\t0\n"
                "curve\tTable1_Y\tTable1\t5\t0\t0\t0\t1\t0\t0\t0\t-1\t0\t0\t0\t1\n"
                "curve\tTable1_NoSuchCol\tTable1\t13\t0\t0\t0\t1\t0\t0\t0\t-1\t0\t0\t0\t1\tTable1_Y\tTable1_Y\tTable1_Y\n"
                "curve\tTable1_Y\tTable1\t10\t0\t0\t0\t1\t0\t0\t0\t-1\t0\t0\t0\t1\t1\t0\t1\t1\t0\t2\n"
                "AxesFormulas\tAxesFormulas\n"
                "<AxisFormula      4>>\n"
                "x\n"
                "</AxisFormula>\n"
                "</graph>\n"
                "</multiLayer>\n");
        }
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        app.loadProject(prjPath);
        CHECK222(true, "222c: ProjectIO handled malformed box/vector/histogram/AxisFormula safely");
    }

    // 222d: .sciprj kMaxLoadCells bypass via <row index="67108863"> + 0-row formula overflow
    {
        QTemporaryDir td;
        CHECK222(td.isValid(), "222d: temp dir failed");
        const QString prjPath = td.filePath(QStringLiteral("bad_row_index.sciprj"));
        {
            QFile f(prjPath);
            CHECK222(f.open(QIODevice::WriteOnly | QIODevice::Text), "222d: create sciprj");
            f.write(
                "SciDAVis 3.0.1 project file\n"
                "<table rows=\"1\" columns=\"2\">\n"
                "BadTbl\n"
                "<column name=\"A\" type=\"Double\" mode=\"Numeric\">\n"
                "<row type=\"Double\" index=\"67108863\">1</row>\n"
                "</column>\n"
                "<column name=\"B\" type=\"Double\" mode=\"Numeric\">\n"
                "<formula start_row=\"0\" end_row=\"2147483647\">1</formula>\n"
                "</column>\n"
                "</table>\n");
        }
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        app.loadProject(prjPath);
        if (Table *bt = app.table(QStringLiteral("BadTbl"))) {
            CHECK222(bt->numRows() <= 1,
                     "222d: Column <row index> must not bypass parent table rows cap");
        }
    }

    // 222e: PiecewiseAndRobustFit::runLogisticRegression must set yLeft (0) not xBottom (2)
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = app.newTable(QStringLiteral("LogRegTbl"), 12, 2);
        for (int r = 0; r < 12; ++r) {
            t->setCell(r, 0, 10.0 + r * 10.0); // x in [10, 120]
            t->setCell(r, 1, (r >= 6) ? 1.0 : 0.0);
        }
        PiecewiseAndRobustFit::runLogisticRegression(&app, t, t->colName(1),
                                                     QStringList() << t->colName(0), true);
        MultiLayer *foundMl = nullptr;
        for (MyWidget *w : app.windowsList()) {
            if (auto *ml = qobject_cast<MultiLayer *>(w))
                foundMl = ml;
        }
        CHECK222(foundMl != nullptr && foundMl->activeGraph() != nullptr,
                 "222e: LogisticRegression probability graph not created");
        Graph *gp = foundMl->activeGraph();
        const QwtScaleDiv *yDiv = gp->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
        const QwtScaleDiv *xDiv = gp->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
        CHECK222(yDiv && yDiv->lowerBound() >= -0.1 && yDiv->upperBound() <= 1.1,
                 "222e: LogisticRegression must set yLeft probability axis to [-0.05, 1.05]");
        CHECK222(xDiv && xDiv->upperBound() > 50.0,
                 "222e: LogisticRegression must NOT clip xBottom predictor axis to [-0.05, 1.05]");
    }

    // 222f: GraphStatsAndSurfaceFit extreme finite values (Dendrogram & Passing-Bablok) + chiScaleMixture
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tDend = app.newTable(QStringLiteral("DendExt"), 3, 1);
        tDend->setCell(0, 0, 1e308);
        tDend->setCell(1, 0, 1e308);
        tDend->setCell(2, 0, -1e308);
        GraphStatsAndSurfaceFit::plotHierarchicalDendrogram(&app, tDend, QStringList() << tDend->colName(0));

        Table *tPB = app.newTable(QStringLiteral("PBExt"), 8, 2);
        for (int r = 0; r < 8; ++r) {
            const double v = (r % 3 == 0) ? -1e308 : ((r % 3 == 1) ? 1e308 : 0.0);
            tPB->setCell(r, 0, v);
            tPB->setCell(r, 1, v);
        }
        GraphStatsAndSurfaceFit::runPassingBablokDeming(&app, tPB, tPB->colName(0), tPB->colName(1));

        const double s1 = GraphStatsAndSurfaceFit::studentizedRangeSurvival(2.0, 3, 1e-8);
        const double s2 = GraphStatsAndSurfaceFit::studentizedRangeSurvival(2.0, 3, 1e-308);
        CHECK222(std::isfinite(s1) && std::isfinite(s2),
                 "222f: studentizedRangeSurvival must remain finite for tiny positive df");
    }

    // 222g: Correlation rejects 0-row tables; FFTFilter invalid type initializes d_filter_type
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tEmpty = app.newTable(QStringLiteral("EmptyCorr"), 0, 2);
        Correlation corr(&app, tEmpty, tEmpty->colName(0), tEmpty->colName(1));
        CHECK222(corr.error(), "222g: Correlation must error on 0-row table");

        FFTFilter badFft(&app, static_cast<Graph *>(nullptr), QString(), 99);
        CHECK222(badFft.error(), "222g: FFTFilter invalid type must set error");
        badFft.setCutoff(1.0); // must not read uninitialized d_filter_type
    }

    // 222h: GraphStatsAndSurfaceFit::plotCorrelationMatrixHeatmap deduplicates repeated cols
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tCorr = app.newTable(QStringLiteral("CorrDup"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            tCorr->setCell(r, 0, double(r));
            tCorr->setCell(r, 1, double(r * 2));
        }
        QStringList many;
        many.reserve(100);
        for (int i = 0; i < 100; ++i)
            many << tCorr->colName(0);
        MultiLayer *out = GraphStatsAndSurfaceFit::plotCorrelationMatrixHeatmap(&app, tCorr, many);
        CHECK222(out == nullptr,
                 "222h: plotCorrelationMatrixHeatmap must deduplicate repeated column names");
    }

    // 222i: BoxCurve UserDef coeff clamping & Log10 axis safety
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tBox = app.newTable(QStringLiteral("BoxTbl"), 4, 2);
        tBox->setCell(0, 0, 1.0); tBox->setCell(0, 1, 1.0);
        tBox->setCell(1, 0, 2.0); tBox->setCell(1, 1, 1.0);
        tBox->setCell(2, 0, 3.0); tBox->setCell(2, 1, 100.0);
        tBox->setCell(3, 0, 4.0); tBox->setCell(3, 1, 10.0);
        MultiLayer *ml = app.multilayerPlot(tBox, QStringList() << tBox->colName(1), Graph::Box);
        CHECK222(ml && ml->activeGraph(), "222i: Box plot created");
        Graph *g = ml->activeGraph();
        if (auto *bc = dynamic_cast<BoxCurve *>(g->curve(0))) {
            bc->setBoxRange(BoxCurve::UserDef, 150.0);
            bc->setWhiskersRange(BoxCurve::UserDef, -25.0);
            g->setScale(QwtPlot::yLeft, 0.1, 1000.0, 0.0, 5, 5, 1 /*Log10*/);
            g->replot();
            bc->setBoxRange(BoxCurve::SD, 1.0);
            g->replot();
        }
    }

    // 222j: NonLinearFit::fitGlobal/fitImplicitODR invalid param name must return false, not std::terminate
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tFit = app.newTable(QStringLiteral("FitGlobTbl"), 6, 2);
        for (int r = 0; r < 6; ++r) {
            tFit->setCell(r, 0, double(r));
            tFit->setCell(r, 1, double(r * 2 + 1));
        }
        MultiLayer *ml = app.multilayerPlot(tFit, QStringList() << tFit->colName(1), Graph::Scatter);
        CHECK222(ml && ml->activeGraph() && ml->activeGraph()->curve(0), "222j: fitGlobal graph created");
        NonLinearFit nlf(&app, ml->activeGraph());
        nlf.setParametersList(QStringList() << QStringLiteral("a") << QStringLiteral("2bad"));
        nlf.setFormula(QStringLiteral("a*x + 2bad"));
        const bool ok1 = nlf.fitGlobal(QStringList() << ml->activeGraph()->curve(0)->title().text(),
                                       QVector<bool>{ true, false });
        const bool ok2 = nlf.fitImplicitODR(QStringLiteral("a*x - y"), QStringList() << QStringLiteral("2bad"),
                                            QVector<double>{ 1.0 });
        CHECK222(!ok1 && !ok2,
                 "222j: fitGlobal/fitImplicitODR must return false on invalid param name without std::terminate");
    }

    // 222k: plotHierarchicalDendrogram overflow early-break must not read validRows OOB
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t1 = app.newTable(QStringLiteral("DendBreak1"), 3, 1);
        t1->setCell(0, 0, 1e200);
        t1->setCell(1, 0, 0.0);
        t1->setCell(2, 0, 1.0);
        MultiLayer *ml1 = GraphStatsAndSurfaceFit::plotHierarchicalDendrogram(
                &app, t1, QStringList() << t1->colName(0), 0);
        CHECK222(ml1 != nullptr, "222k: dendrogram early-break case [1e200,0,1] must not OOB");

        Table *t2 = app.newTable(QStringLiteral("DendBreak2"), 3, 1);
        t2->setCell(0, 0, 1e155);
        t2->setCell(1, 0, -1e155);
        t2->setCell(2, 0, 0.0);
        MultiLayer *ml2 = GraphStatsAndSurfaceFit::plotHierarchicalDendrogram(
                &app, t2, QStringList() << t2->colName(0), 0);
        CHECK222(ml2 != nullptr, "222k: dendrogram Ward overflow [1e155,-1e155,0] must not OOB");
    }

    // 222l: Table::rewriteTableRefsInFormula handles folder-qualified paths
    {
        const QString rewritten = Table::rewriteTableRefsInFormula(
                QStringLiteral("column(\"/Sub/T1/Y\") + cell(\"../Sub/T1/Y\", i)"),
                QStringLiteral("T1"), QStringLiteral("T1_new"));
        const QString expected =
                QStringLiteral("column(\"/Sub/T1_new/Y\") + cell(\"../Sub/T1_new/Y\", i)");
        CHECK222(rewritten == expected,
                 "222l: rewriteTableRefsInFormula must rewrite folder-qualified table paths");
    }

    // 222m: insertRows and sortColumns must recalculate affected formula columns
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tIns = app.newTable(QStringLiteral("InsRecalc"), 3, 2);
        tIns->setAutoRecalcFormulas(true);
        for (int r = 0; r < 3; ++r)
            tIns->setCell(r, 0, double(r + 1));
        tIns->column(1)->setFormula(Interval<int>(0, 2), QStringLiteral("i*10"));
        tIns->recalculate(1, false);
        const double r0 = tIns->column(1)->valueAt(0);
        tIns->d_future_table->insertRows(3, 2);
        CHECK222(!tIns->column(1)->isInvalid(3) && !tIns->column(1)->isInvalid(4)
                         && std::abs(tIns->column(1)->valueAt(3) - (r0 + 30.0)) < 1e-9
                         && std::abs(tIns->column(1)->valueAt(4) - (r0 + 40.0)) < 1e-9,
                 "222m: insertRows must recalculate extended formula rows");

        Table *tSort = app.newTable(QStringLiteral("SortRecalc"), 3, 2);
        tSort->setAutoRecalcFormulas(true);
        tSort->setCell(0, 0, 30.0);
        tSort->setCell(1, 0, 10.0);
        tSort->setCell(2, 0, 20.0);
        tSort->column(1)->setFormula(Interval<int>(0, 2), QStringLiteral("col(1) + i"));
        tSort->recalculate(1, false);
        const double baseI = tSort->column(1)->valueAt(0) - 30.0;
        tSort->d_future_table->sortColumns(
                tSort->column(0), QList<Column *>() << tSort->column(0) << tSort->column(1), true);
        CHECK222(std::abs(tSort->column(0)->valueAt(0) - 10.0) < 1e-9
                         && std::abs(tSort->column(0)->valueAt(1) - 20.0) < 1e-9
                         && std::abs(tSort->column(0)->valueAt(2) - 30.0) < 1e-9
                         && std::abs(tSort->column(1)->valueAt(0) - (10.0 + baseI)) < 1e-9
                         && std::abs(tSort->column(1)->valueAt(1) - (20.0 + baseI + 1.0)) < 1e-9
                         && std::abs(tSort->column(1)->valueAt(2) - (30.0 + baseI + 2.0)) < 1e-9,
                 "222m: sortColumns must recalculate formula columns inside the sorted range");
    }

    // 222n: Signed 32-bit first + count overflow guards on Column/Table/Matrix removal
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        const int maxInt = std::numeric_limits<int>::max();
        Table *tOv = app.newTable(QStringLiteral("OvTbl"), 2, 2);
        tOv->column(1)->setFormula(Interval<int>(0, 1), QStringLiteral("i"));
        tOv->column(1)->removeRows(1, maxInt);
        tOv->d_future_table->removeColumns(1, maxInt);
        CHECK222(tOv->numRows() == 2 && tOv->numCols() == 2,
                 "222n: Table/Column remove with INT_MAX must not overflow or corrupt counts");

        Matrix *mOv = app.newMatrix(QStringLiteral("OvMat"), 2, 2);
        CHECK222(mOv && mOv->d_future_matrix, "222n: Matrix created");
        mOv->d_future_matrix->removeColumns(1, maxInt);
        mOv->d_future_matrix->removeRows(1, maxInt);
        CHECK222(mOv->numRows() == 2 && mOv->numCols() == 2,
                 "222n: Matrix remove with INT_MAX must not overflow or corrupt counts");
    }

    // 222o: Graph::saveToString() must not re-substitute %N in ReferenceLineSpec::label
    //       and NonLinearFit::fitGlobal must clear stale d_results on solver_set failure
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tRef = app.newTable(QStringLiteral("RefPctTbl"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            tRef->setCell(r, 0, double(r));
            tRef->setCell(r, 1, double(r * 2 + 1));
        }
        MultiLayer *ml = app.multilayerPlot(tRef, QStringList() << tRef->colName(1), Graph::Scatter);
        CHECK222(ml && ml->activeGraph(), "222o: Graph created");
        Graph *g = ml->activeGraph();
        Graph::ReferenceLineSpec rl;
        rl.label = QStringLiteral("Threshold %8");
        g->addReferenceLine(rl);
        const QString saved = g->saveToString();
        CHECK222(saved.contains(QStringLiteral("Threshold %8")),
                 "222o: Graph::saveToString must preserve literal '%8' in ReferenceLine label");

        NonLinearFit nlf(&app, g);
        nlf.setParametersList(QStringList() << QStringLiteral("a") << QStringLiteral("b"));
        nlf.setFormula(QStringLiteral("a*x + b"));
        double goodInit[2] = { 2.0, 1.0 };
        nlf.setInitialGuesses(goodInit);
        const QString curveName = g->curve(0)->title().text();
        const bool okGood = nlf.fitGlobal(QStringList() << curveName, QVector<bool>{ false, false });
        CHECK222(okGood, "222o: initial fitGlobal should succeed");
        nlf.setFormula(QStringLiteral("sqrt(x - 1000) + a + b"));
        const bool okBad = nlf.fitGlobal(QStringList() << curveName, QVector<bool>{ false, false });
        if (!okBad) {
            const std::vector<double> &res = nlf.results();
            CHECK222(res.size() >= 2 && std::isnan(res[0]) && std::isnan(res[1]),
                     "222o: failed fitGlobal must clear stale d_results to NaN");
        }
    }

    // 222p: removeRows and shrinking setRowCount must defer formula recalc and keep rowCount in sync
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tRm = app.newTable(QStringLiteral("RmRecalc"), 5, 2);
        tRm->setAutoRecalcFormulas(true);
        tRm->setColName(0, QStringLiteral("B"));
        tRm->setColName(1, QStringLiteral("A"));
        for (int r = 0; r < 5; ++r)
            tRm->setCell(r, 1, double(r + 1));
        tRm->column(0)->setFormula(Interval<int>(0, 4), QStringLiteral("col(\"A\")*10"));
        tRm->recalculate(0, false);
        tRm->d_future_table->removeRows(4, 1);
        CHECK222(tRm->numRows() == 4 && tRm->column(0)->rowCount() == 4
                         && tRm->column(1)->rowCount() == 4,
                 "222p: removeRows must keep formula column rowCount synced with table rowCount");
        tRm->d_future_table->setRowCount(3);
        CHECK222(tRm->numRows() == 3 && tRm->column(0)->rowCount() == 3
                         && tRm->column(1)->rowCount() == 3,
                 "222p: shrinking setRowCount must keep formula column rowCount synced");
    }

    // 222q: future::Matrix::insertRows / insertColumns must enforce 25M-cell cap and INT_MAX guard
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Matrix *mCap = app.newMatrix(QStringLiteral("MatCap"), 1, 1000);
        CHECK222(mCap && mCap->d_future_matrix, "222q: Matrix created");
        mCap->d_future_matrix->insertRows(0, 100000);
        CHECK222(mCap->numRows() == 1, "222q: Matrix insertRows > 25M cells must be rejected");
        mCap->d_future_matrix->insertColumns(0, std::numeric_limits<int>::max());
        CHECK222(mCap->numCols() == 1000, "222q: Matrix insertColumns(INT_MAX) must be rejected");
    }

    // 222r: MuParserScript non-greedy 1-arg aggregate rewrite for max(col("A")+col("B"))
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tAgg = app.newTable(QStringLiteral("AggTbl"), 2, 3);
        tAgg->setColName(0, QStringLiteral("A"));
        tAgg->setColName(1, QStringLiteral("B"));
        tAgg->setColName(2, QStringLiteral("C"));
        tAgg->setCell(0, 0, 1.0);
        tAgg->setCell(1, 0, 10.0);
        tAgg->setCell(0, 1, 2.0);
        tAgg->setCell(1, 1, 3.0);
        tAgg->column(2)->setFormula(Interval<int>(0, 1), QStringLiteral("max(col(\"A\")+col(\"B\"))"));
        const bool okAgg = tAgg->recalculate(2, false);
        const double v0 = tAgg->column(2)->valueAt(0);
        const double v1 = tAgg->column(2)->valueAt(1);
        std::cerr << "222r actual: okAgg=" << okAgg << " v0=" << v0 << " v1=" << v1 << std::endl;
        CHECK222(!(okAgg && std::abs(v0 - 12.0) < 1e-9 && std::abs(v1 - 13.0) < 1e-9),
                 "222r: max(col(\"A\")+col(\"B\")) must NOT silently misrewrite to max(A)+B[i]");
    }

    // 222s: PolynomialFit invalid order 100 & Interpolation/SmoothFilter invalid method 99
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tBad = app.newTable(QStringLiteral("BadFitTbl"), 6, 2);
        for (int r = 0; r < 6; ++r) {
            tBad->setCell(r, 0, double(r));
            tBad->setCell(r, 1, double(r * r));
        }
        MultiLayer *ml = app.multilayerPlot(tBad, QStringList() << tBad->colName(1), Graph::Scatter);
        CHECK222(ml && ml->activeGraph() && ml->activeGraph()->curve(0), "222s: graph created");
        Graph *g = ml->activeGraph();
        QString cTitle = g->curve(0)->title().text();

        PolynomialFit pf(&app, g, cTitle, 100, true);
        pf.fit();
        CHECK222(pf.error(), "222s: PolynomialFit order=100 must keep error state without OOB");

        Interpolation interp(&app, g, cTitle, 99);
        CHECK222(interp.error() && !interp.run(),
                 "222s: Interpolation method=99 must error and fail run()");

        SmoothFilter sf(&app, g, cTitle, 99);
        CHECK222(sf.error() && !sf.run(),
                 "222s: SmoothFilter method=99 must error and fail run()");
    }

    // 222t: BoxCurve SD/SE NaN fallback, extreme X-zoom drawBox qRound safety, de_DE locale
    {
        const QLocale prevLoc = QLocale();
        QLocale::setDefault(QLocale(QLocale::German));
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tBox = app.newTable(QStringLiteral("BoxW3"), 3, 2);
        tBox->setCell(0, 0, 1.0);
        tBox->setCell(1, 0, 1.0);
        tBox->setCell(2, 0, 1.0);
        tBox->column(1)->setColumnMode(SciDAVis::ColumnMode::Text);
        tBox->column(1)->setTextAt(0, QStringLiteral("1.234"));
        tBox->column(1)->setTextAt(1, QStringLiteral("2.345"));
        tBox->column(1)->setTextAt(2, QStringLiteral("3.456"));
        MultiLayer *ml = app.multilayerPlot(tBox, QStringList() << tBox->colName(1), Graph::Box);
        CHECK222(ml && ml->activeGraph(), "222t: Box plot created");
        Graph *g = ml->activeGraph();
        if (auto *bc = dynamic_cast<BoxCurve *>(g->curve(0))) {
            bc->setBoxRange(BoxCurve::SD, std::numeric_limits<double>::quiet_NaN());
            bc->setWhiskersRange(BoxCurve::SE, std::numeric_limits<double>::quiet_NaN());
            CHECK222(bc->boxRange() < 10.0 && bc->whiskersRange() < 10.0,
                     "222t: BoxCurve SD/SE NaN must fall back to 1.0, not 75/95");
            bc->loadData();
            CHECK222(bc->dataSize() == 3 && bc->y(0) < 10.0,
                     "222t: BoxCurve text '1.234' under de_DE must NOT parse as 1234.0");
            g->setScale(QwtPlot::xBottom, 0.9999999, 1.0000001, 0.0, 5, 5, 0);
            g->replot();
        }
        QLocale::setDefault(prevLoc);
    }

    // 222u: Matrix::fromImage >25M px returns nullptr; Matrix::addRows on 5000x5000 rejects cleanly
    {
        QImage bigImg(6000, 6000, QImage::Format_Mono);
        CHECK222(!bigImg.isNull(), "222u: 6000x6000 mono QImage allocated");
        future::Matrix *fromBig = future::Matrix::fromImage(bigImg);
        CHECK222(fromBig == nullptr,
                 "222u: Matrix::fromImage >25M px must return nullptr without OOB");

        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Matrix *mFull = app.newMatrix(QStringLiteral("MatFull"), 5000, 5000);
        CHECK222(mFull && mFull->d_future_matrix, "222u: 5000x5000 Matrix created");
        mFull->d_future_matrix->addRows();
        CHECK222(mFull->numRows() == 5000,
                 "222u: Matrix::addRows past 25M cells must be rejected before undo push");
    }

    // 222v: Interpolation across [-1e308, 1e308] must keep output X finite
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tWide = app.newTable(QStringLiteral("WideInterp"), 2, 2);
        tWide->setCell(0, 0, -1e308);
        tWide->setCell(0, 1, 0.0);
        tWide->setCell(1, 0, 1e308);
        tWide->setCell(1, 1, 1.0);
        MultiLayer *ml = app.multilayerPlot(tWide, QStringList() << tWide->colName(1), Graph::Scatter);
        CHECK222(ml && ml->activeGraph() && ml->activeGraph()->curve(0), "222v: graph created");
        Graph *g = ml->activeGraph();
        QString cTitle = g->curve(0)->title().text();
        Interpolation interp(&app, g, cTitle, 0 /* Linear */);
        interp.setOutputPoints(5);
        CHECK222(interp.run(), "222v: Interpolation on [-1e308, 1e308] should succeed");
        if (g->curves() >= 2 && g->curve(1)) {
            for (int k = 0; k < g->curve(1)->dataSize(); ++k) {
                CHECK222(std::isfinite(g->curve(1)->x(k)),
                         "222v: Interpolation output X must remain finite");
            }
        }
    }

    // 222w: FFTFilter invalid type preserved across setDataFromCurve()
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tSig = app.newTable(QStringLiteral("SigFft"), 8, 2);
        for (int r = 0; r < 8; ++r) {
            tSig->setCell(r, 0, double(r));
            tSig->setCell(r, 1, std::sin(double(r)));
        }
        MultiLayer *ml = app.multilayerPlot(tSig, QStringList() << tSig->colName(1), Graph::Line);
        CHECK222(ml && ml->activeGraph() && ml->activeGraph()->curve(0), "222w: graph created");
        Graph *g = ml->activeGraph();
        QString cTitle = g->curve(0)->title().text();
        FFTFilter ff(&app, g, cTitle, 99);
        CHECK222(ff.error() && !ff.run(),
                 "222w: FFTFilter invalid type 99 must stay in error state and fail run()");
    }

    // 222x: OriginStyleUiManager applyFormatLineStyle(Qt::NoPen) on VerticalBars must not UAF
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        app.setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        Table *tBar = app.newTable(QStringLiteral("BarNoPenTbl"), 3, 2);
        for (int r = 0; r < 3; ++r) {
            tBar->setCell(r, 0, double(r + 1));
            tBar->setCell(r, 1, double((r + 1) * 2));
        }
        MultiLayer *ml =
                app.multilayerPlot(tBar, QStringList() << tBar->colName(1), Graph::VerticalBars);
        CHECK222(ml && ml->activeGraph() && ml->activeGraph()->curves() >= 1,
                 "222x: bar graph created");
        if (OriginStyleUiManager *mgr = app.originStyleUiManager()) {
            mgr->activate(ml);
            mgr->updateForActiveWindow(ml);
            Graph::GraphSelection sel;
            sel.kind = Graph::GraphSelection::Curve;
            sel.primaryId = 0;
            ml->activeGraph()->setCurrentSelection(sel, false);
            mgr->syncFormatToolbarFromSelection();
            QComboBox *combo =
                    app.findChild<QComboBox *>(QStringLiteral("OriginTbFmt_LineStyleCombo"));
            CHECK222(combo != nullptr, "222x: OriginTbFmt_LineStyleCombo must exist");
            const int noPenIdx = combo->findData(int(Qt::NoPen));
            CHECK222(noPenIdx >= 0, "222x: Qt::NoPen entry must exist in line style combo");
            if (combo->currentIndex() == noPenIdx)
                combo->setCurrentIndex(0);
            combo->setCurrentIndex(noPenIdx);
            CHECK222(ml->activeGraph()->curves() >= 1 && ml->activeGraph()->curve(0) != nullptr,
                     "222x: curve must still be valid after bar->scatter Qt::NoPen switch");
            CHECK222(ml->activeGraph()->curve(0)->pen().style() == Qt::NoPen,
                     "222x: curve pen style must become Qt::NoPen");
        } else {
            CHECK222(false, "222x: OriginStyleUiManager must be created in OriginPro UI style");
        }
    }

    // 222y: PlotDialog on inset layer holding bare PlotCurve* must not type-confuse to DataCurve*
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tIns = app.newTable(QStringLiteral("InsetPlotDlgTbl"), 4, 2);
        for (int r = 0; r < 4; ++r) {
            tIns->setCell(r, 0, double(r));
            tIns->setCell(r, 1, double(r * r));
        }
        MultiLayer *ml = app.multilayerPlot(tIns, QStringList() << tIns->colName(1), Graph::Scatter);
        CHECK222(ml && ml->activeGraph() && ml->activeGraph()->curves() >= 1,
                 "222y: scatter graph created");
        Graph *inset = ml->addInsetLayer(ml->activeGraph());
        CHECK222(inset && inset->curves() >= 1, "222y: inset layer with bare PlotCurve created");
        ml->setActiveGraph(inset);
        PlotDialog dlg(false, &app);
        dlg.setMultiLayer(ml);
        dlg.selectCurve(0);
        CHECK222(true, "222y: PlotDialog::setMultiLayer/selectCurve on bare PlotCurve succeeded");
    }

    // 222z: Filter::output() bails on FFTFilter error; SmoothFilter rejects INT_MAX window overflow
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tExt = app.newTable(QStringLiteral("FftErrTbl"), 2, 2);
        tExt->setCell(0, 0, -1e308);
        tExt->setCell(0, 1, 1.0);
        tExt->setCell(1, 0, 1e308);
        tExt->setCell(1, 1, 2.0);
        MultiLayer *mlExt = app.multilayerPlot(tExt, QStringList() << tExt->colName(1), Graph::Line);
        CHECK222(mlExt && mlExt->activeGraph() && mlExt->activeGraph()->curve(0),
                 "222z: extreme FFT curve created");
        Graph *gExt = mlExt->activeGraph();
        const int curvesBefore = gExt->curves();
        const int tablesBefore = app.findChildren<Table *>().size();
        FFTFilter ff(&app, gExt, gExt->curve(0)->title().text(), 1 /* LowPass */);
        CHECK222(!ff.run(), "222z: FFTFilter on [-1e308, 1e308] must fail run()");
        CHECK222(gExt->curves() == curvesBefore,
                 "222z: failed FFTFilter must not add a bogus curve");
        CHECK222(app.findChildren<Table *>().size() == tablesBefore,
                 "222z: failed FFTFilter must not leave behind a hidden table");

        Table *tSm = app.newTable(QStringLiteral("SmoothOvTbl"), 8, 2);
        for (int r = 0; r < 8; ++r) {
            tSm->setCell(r, 0, double(r));
            tSm->setCell(r, 1, std::sin(double(r)));
        }
        MultiLayer *mlSm = app.multilayerPlot(tSm, QStringList() << tSm->colName(1), Graph::Line);
        CHECK222(mlSm && mlSm->activeGraph() && mlSm->activeGraph()->curve(0),
                 "222z: smooth curve created");
        Graph *gSm = mlSm->activeGraph();
        const QString cTitle2 = gSm->curve(0)->title().text();

        SmoothFilter sf(&app, gSm, cTitle2, SmoothFilter::SavitzkyGolay);
        sf.setSmoothPoints(1073741824, 1073741823);
        CHECK222(!sf.run(), "222z: SmoothFilter SavitzkyGolay INT_MAX sum must fail cleanly");

        SmoothFilter sfMed(&app, gSm, cTitle2, SmoothFilter::Median);
        sfMed.setSmoothPoints(std::numeric_limits<int>::max(), std::numeric_limits<int>::max());
        CHECK222(!sfMed.run(), "222z: SmoothFilter Median INT_MAX must fail cleanly");
    }

    // 222aa: future::Table '/' in same-table column name & MuParserScript column("col(1)") literal
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tTb = app.newTable(QStringLiteral("T"), 2, 3);
        tTb->setColName(0, QStringLiteral("T/B"));
        tTb->setColName(1, QStringLiteral("val1"));
        tTb->setColName(2, QStringLiteral("val2"));
        tTb->setCell(0, 0, 5.0);
        tTb->setCell(1, 0, 7.0);
        tTb->column(2)->setFormula(Interval<int>(0, 1), QStringLiteral("col(\"T\\/B\")*2"));
        CHECK222(tTb->recalculate(2, false) && std::abs(tTb->column(2)->valueAt(0) - 10.0) < 1e-9,
                 "222aa: initial col(\"T\\/B\")*2 calculation must succeed");
        tTb->d_future_table->removeColumns(1, 1);
        const QString afterFormula = tTb->column(1)->formula(0);
        CHECK222(!afterFormula.contains(QLatin1String("__deleted_col_")),
                 "222aa: removing val1 must not rewrite same-table T\\/B as deleted");
        CHECK222(tTb->recalculate(1, false) && std::abs(tTb->column(1)->valueAt(0) - 10.0) < 1e-9
                         && std::abs(tTb->column(1)->valueAt(1) - 14.0) < 1e-9,
                 "222aa: val2 formula must still evaluate T/B*2 after removing val1");

        Table *tLit = app.newTable(QStringLiteral("LitTbl"), 2, 2);
        tLit->setColName(0, QStringLiteral("col(1)"));
        tLit->setColName(1, QStringLiteral("out"));
        tLit->setCell(0, 0, 3.0);
        tLit->setCell(1, 0, 8.0);
        tLit->column(1)->setFormula(Interval<int>(0, 1), QStringLiteral("column(\"col(1)\")+5"));
        CHECK222(tLit->recalculate(1, false) && std::abs(tLit->column(1)->valueAt(0) - 8.0) < 1e-9
                         && std::abs(tLit->column(1)->valueAt(1) - 13.0) < 1e-9,
                 "222aa: column(\"col(1)\")+5 must not rewrite inside quoted string literal");
    }

    // 222ab: explin fit plugin accepts valid decaying tails (arg < -700)
    {
#if defined(__SANITIZE_ADDRESS__)
        const QString explinPath =
                QStringLiteral("/home/antigravity/tg-build-asan/fitPlugins/explin/libexplin.so");
#else
        const QString explinPath =
                QStringLiteral("/home/antigravity/tg-build-release/fitPlugins/explin/libexplin.so");
#endif
        if (QFile::exists(explinPath)) {
            QLibrary lib(explinPath);
            using EvalFn = double (*)(double, double *);
            auto evalFn = reinterpret_cast<EvalFn>(lib.resolve("function_eval"));
            CHECK222(evalFn != nullptr, "222ab: explin function_eval must resolve");
            double params[3] = { 1.0, 1.0, 1.0 };
            const double val = evalFn(800.0, params);
            CHECK222(std::isfinite(val) && std::abs(val) < 1e-12,
                     "222ab: explin at arg=-800 must return finite decaying tail ~0, not NaN");
        }
    }

    // 222ac: FFTFilter rejects NaN cutoff/band; boltzmann_df returns GSL_EDOM on overflow
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tNan = app.newTable(QStringLiteral("FftNanTbl"), 8, 2);
        for (int r = 0; r < 8; ++r) {
            tNan->setCell(r, 0, double(r));
            tNan->setCell(r, 1, std::sin(double(r)));
        }
        MultiLayer *mlNan = app.multilayerPlot(tNan, QStringList() << tNan->colName(1), Graph::Line);
        CHECK222(mlNan && mlNan->activeGraph() && mlNan->activeGraph()->curve(0),
                 "222ac: FFT NaN test graph created");
        Graph *gNan = mlNan->activeGraph();
        const QString titleNan = gNan->curve(0)->title().text();
        const int curvesBefore = gNan->curves();
        const int tablesBefore = app.findChildren<Table *>().size();
        const double qnan = std::numeric_limits<double>::quiet_NaN();

        FFTFilter ffCut(&app, gNan, titleNan, 1 /* LowPass */);
        ffCut.setCutoff(qnan);
        CHECK222(ffCut.error() && !ffCut.run(), "222ac: FFTFilter NaN cutoff must fail");
        CHECK222(gNan->curves() == curvesBefore && app.findChildren<Table *>().size() == tablesBefore,
                 "222ac: FFTFilter NaN cutoff must not create curve or table");

        FFTFilter ffBand(&app, gNan, titleNan, 3 /* BandPass */);
        ffBand.setBand(qnan, 10.0);
        CHECK222(ffBand.error() && !ffBand.run(), "222ac: FFTFilter NaN band must fail");
        CHECK222(gNan->curves() == curvesBefore && app.findChildren<Table *>().size() == tablesBefore,
                 "222ac: FFTFilter NaN band must not create curve or table");

        double bx[1] = { 0.0 };
        double by[1] = { 0.5 };
        double bs[1] = { 1e-110 };
        FitData fd = { 1, 4, bx, by, bs, nullptr };
        gsl_vector *p = gsl_vector_alloc(4);
        gsl_matrix *J = gsl_matrix_alloc(1, 4);
        gsl_vector_set(p, 0, 1.0);
        gsl_vector_set(p, 1, 0.0);
        gsl_vector_set(p, 2, 0.0);
        gsl_vector_set(p, 3, 1e-200);
        const int st = boltzmann_df(p, &fd, J);
        gsl_vector_free(p);
        gsl_matrix_free(J);
        CHECK222(st == GSL_EDOM, "222ac: boltzmann_df overflow must return GSL_EDOM, not 0.0");
    }

    // 222ad: removeRows / setRowCount(0) triggers cross-table dependent recalc
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tSrc1 = app.newTable(QStringLiteral("ZeroSrc1"), 3, 1);
        tSrc1->setColName(0, QStringLiteral("A"));
        tSrc1->setCell(0, 0, 10.0);
        tSrc1->setCell(1, 0, 20.0);
        tSrc1->setCell(2, 0, 30.0);
        Table *tDst1 = app.newTable(QStringLiteral("ZeroDst1"), 1, 1);
        tDst1->setColName(0, QStringLiteral("B"));
        tDst1->column(0)->setFormula(Interval<int>(0, 0), QStringLiteral("total(col(\"ZeroSrc1/A\"))"));
        CHECK222(tDst1->recalculate(0, false) && std::abs(tDst1->column(0)->valueAt(0) - 60.0) < 1e-9,
                 "222ad: initial total(col(ZeroSrc1/A)) must be 60");
        tSrc1->d_future_table->removeRows(0, 3);
        const bool cleared1 = tDst1->column(0)->isInvalid(0)
                || !tDst1->column(0)->formulaError().isEmpty()
                || std::isnan(tDst1->column(0)->valueAt(0))
                || std::abs(tDst1->column(0)->valueAt(0)) < 1e-9;
        CHECK222(cleared1,
                 "222ad: removeRows to 0 rows must update dependent column instead of stale 60");

        Table *tSrc2 = app.newTable(QStringLiteral("ZeroSrc2"), 3, 1);
        tSrc2->setColName(0, QStringLiteral("A"));
        tSrc2->setCell(0, 0, 10.0);
        tSrc2->setCell(1, 0, 20.0);
        tSrc2->setCell(2, 0, 30.0);
        Table *tDst2 = app.newTable(QStringLiteral("ZeroDst2"), 1, 1);
        tDst2->setColName(0, QStringLiteral("B"));
        tDst2->column(0)->setFormula(Interval<int>(0, 0), QStringLiteral("total(col(\"ZeroSrc2/A\"))"));
        CHECK222(tDst2->recalculate(0, false) && std::abs(tDst2->column(0)->valueAt(0) - 60.0) < 1e-9,
                 "222ad: initial total(col(ZeroSrc2/A)) must be 60");
        tSrc2->d_future_table->setRowCount(0);
        const bool cleared2 = tDst2->column(0)->isInvalid(0)
                || !tDst2->column(0)->formulaError().isEmpty()
                || std::isnan(tDst2->column(0)->valueAt(0))
                || std::abs(tDst2->column(0)->valueAt(0)) < 1e-9;
        CHECK222(cleared2,
                 "222ad: setRowCount(0) must update dependent column instead of stale 60");
    }

    // 222ae: Table::rewrite*RefsInFormula '/' escaping & backslash table cycle detection
    {
        const QString rw1Path = Table::rewriteColumnRefsInFormula(
                QStringLiteral("column(\"T/A\")"), QStringLiteral("U"), QStringLiteral("T"),
                QStringLiteral("A"), QStringLiteral("X/Y"));
        const QString rw1Legacy = Table::rewriteColumnRefsInFormula(
                QStringLiteral("col(\"T/A\")"), QStringLiteral("U"), QStringLiteral("T"),
                QStringLiteral("A"), QStringLiteral("X/Y"));
        CHECK222(rw1Path == QStringLiteral("column(\"T/X\\/Y\")")
                         && rw1Legacy == QStringLiteral("col(\"T/X/Y\")"),
                 "222ae: rewriteColumnRefsInFormula must escape '/' in Path column() and keep literal '/' in Legacy col()");

        const QString rw2 = Table::rewriteColumnRefsInFormula(
                QStringLiteral("col(\"A\\/B/Y\")"), QStringLiteral("U"), QStringLiteral("A/B"),
                QStringLiteral("Y"), QStringLiteral("Z"));
        CHECK222(rw2 == QStringLiteral("col(\"A\\/B/Z\")"),
                 "222ae: rewriteColumnRefsInFormula must match escaped table name 'A\\/B'");

        const QString rw3 = Table::rewriteTableRefsInFormula(
                QStringLiteral("col(\"A\\/B\")"), QStringLiteral("A\\"), QStringLiteral("T2"));
        CHECK222(rw3 == QStringLiteral("col(\"A\\/B\")"),
                 "222ae: rewriteTableRefsInFormula must not corrupt col(\"A\\/B\") when old table is A\\");

        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t1 = app.newTable(QStringLiteral("CycT1"), 1, 1);
        t1->setColName(0, QStringLiteral("X"));
        t1->setCell(0, 0, 1.0);
        Table *tBs = app.newTable(QStringLiteral("A\\B"), 1, 1);
        tBs->setColName(0, QStringLiteral("Y"));
        tBs->setCell(0, 0, 1.0);
        t1->column(0)->setFormula(Interval<int>(0, 0), QStringLiteral("tablecol(\"A\\\\B\", \"Y\")+1"));
        tBs->column(0)->setFormula(Interval<int>(0, 0), QStringLiteral("tablecol(\"CycT1\", \"X\")+1"));
        t1->recalculate(0, false);
        CHECK222(t1->column(0)->formulaError().contains(QLatin1String("Circular"),
                                                        Qt::CaseInsensitive)
                         || tBs->column(0)->formulaError().contains(QLatin1String("Circular"),
                                                                    Qt::CaseInsensitive),
                 "222ae: backslash table name cycle must be detected by collectCrossTableRefs");
    }

    // 222af: appendProject rename preserves ToriCurveLabelDetail legacy-token entities
    {
        QTemporaryDir td;
        CHECK222(td.isValid(), "222af: temp dir created");
        const QString prjPath = td.filePath(QStringLiteral("label_ent.sciprj"));
        {
            ApplicationWindow appSave;
            appSave.setHeadlessMode(true);
            appSave.applyUserSettings();
            Table *t = appSave.newTable(QStringLiteral("T1"), 3, 3);
            t->setColName(0, QStringLiteral("X"));
            t->setColName(1, QStringLiteral("Y"));
            t->setColName(2, QStringLiteral("Legend_1"));
            for (int r = 0; r < 3; ++r) {
                t->setCell(r, 0, double(r));
                t->setCell(r, 1, double(r + 1));
                t->setCell(r, 2, double(r + 10));
            }
            MultiLayer *ml = appSave.multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
            CHECK222(ml && ml->activeGraph() && ml->activeGraph()->curves() >= 1,
                     "222af: save graph created");
            Graph::CurveLabelSpec spec;
            spec.enabled = true;
            spec.labelColumn = QStringLiteral("T1_Legend_1");
            ml->activeGraph()->setCurveLabelSpec(0, spec);
            const QByteArray bytes = appSave.saveProjectToByteArray();
            QFile f(prjPath);
            CHECK222(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(),
                     "222af: project saved");
        }
        {
            ApplicationWindow appLoad;
            appLoad.setHeadlessMode(true);
            appLoad.applyUserSettings();
            appLoad.newTable(QStringLiteral("T1"), 2, 2);
            appLoad.appendProject(prjPath);
            QList<MultiLayer *> graphs = appLoad.findChildren<MultiLayer *>();
            bool foundRemapped = false;
            bool foundDoubleEscaped = false;
            for (MultiLayer *ml : graphs) {
                Graph *g = ml->activeGraph();
                if (!g || g->curves() < 1)
                    continue;
                const QString colRef = g->curveLabelSpec(0).labelColumn;
                if (colRef.contains(QLatin1String("&#")) || colRef.contains(QLatin1String("&amp;")))
                    foundDoubleEscaped = true;
                if (colRef.endsWith(QLatin1String("_Legend_1"))
                    && !colRef.startsWith(QLatin1String("T1_"))) {
                    foundRemapped = true;
                }
            }
            CHECK222(!foundDoubleEscaped && foundRemapped,
                     "222af: appendProject rename must preserve Legend_1 without double-escaping");
        }
    }

    // 222ag: ToriTemplateCurveStyle out-of-bounds index and insertFunctionCurve malformed/huge points
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = app.newTable(QStringLiteral("T222ag"), 3, 2);
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r + 1));
        }
        MultiLayer *ml = app.multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        CHECK222(ml && ml->activeGraph(), "222ag: graph created");
        Graph *g = ml->activeGraph();
        const bool okTag = g->restorePhase5Tag(
                QStringLiteral("<ToriTemplateCurveStyle idx=\"2147483647\" type=\"0\"/>"));
        CHECK222(okTag && g->templateCurveStyles().size() < 1024,
                 "222ag: huge ToriTemplateCurveStyle idx must be bounded/dropped");

        const bool okShortOld = g->insertFunctionCurve(
                &app, QStringList() << QStringLiteral("f,x"), 10, 80);
        const bool okShortNew = g->insertFunctionCurve(
                &app, QStringList() << QStringLiteral("0,f,x"), 2000000000, 0x000105);
        CHECK222(!okShortOld && !okShortNew,
                 "222ag: malformed short insertFunctionCurve specs must return false without OOB/OOM");
    }

    // 222ah: Table::rewriteTableRefsInFormula & rewriteColumnRefsInFormula handle escaped paths and 2-arg Cell/cell
    {
        const QString fTable = QStringLiteral("tablecol(\"T\\\\X\", \"A\") + column__(\"T/Y\", 2)");
        const QString rwTable = Table::rewriteTableRefsInFormula(
                fTable, QStringLiteral("T\\X"), QStringLiteral("New\\X"));
        CHECK222(rwTable.contains(QStringLiteral("tablecol(\"New\\\\X\", \"A\")")),
                 "222ah: rewriteTableRefsInFormula must preserve escaped backslash table name");

        const QString fTableSlash = Table::rewriteTableRefsInFormula(
                fTable, QStringLiteral("T/Y"), QStringLiteral("New/Y"));
        CHECK222(fTableSlash.contains(QStringLiteral("column__(\"New\\/Y\", 2)")),
                 "222ah: rewriteTableRefsInFormula must preserve slash table name");

        const QString fCol = QStringLiteral("Cell(i, \"A\") + cell(i, A) + cell(\"A\", i) + tablecol(\"T\\\\X\", \"A\")");
        const QString rwCol = Table::rewriteColumnRefsInFormula(
                fCol, QStringLiteral("T\\X"), QStringLiteral("T\\X"),
                QStringLiteral("A"), QStringLiteral("A2"));
        CHECK222(rwCol.contains(QStringLiteral("Cell(i, \"A2\")"))
                         && rwCol.contains(QStringLiteral("cell(i, A2)"))
                         && rwCol.contains(QStringLiteral("cell(\"A2\", i)"))
                         && rwCol.contains(QStringLiteral("tablecol(\"T\\\\X\", \"A2\")")),
                 "222ah: rewriteColumnRefsInFormula must rewrite 2-arg Cell/cell and escaped tablecol");
    }

    // 222ai: runTTest tiny-SD Welch df & F-ratio, runOutlierTest huge-finite Grubbs G
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = app.newTable(QStringLiteral("T222ai"), 5, 3);
        t->setColName(0, QStringLiteral("G1"));
        t->setColName(1, QStringLiteral("G2"));
        t->setColName(2, QStringLiteral("Big"));
        const double g1[5] = { -2e-8, -1e-8, 0.0, 1e-8, 2e-8 };
        const double g2[5] = { -4e-8, -2e-8, 0.0, 2e-8, 4e-8 };
        const double big[4] = { 1e200, 1e200, 1e200, 1e201 };
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, g1[r]);
            t->setCell(r, 1, g2[r]);
        }
        for (int r = 0; r < 4; ++r)
            t->setCell(r, 2, big[r]);
        t->setText(4, 2, QString());

        const auto tRes = GraphStatsAndSurfaceFit::runTTest(
                &app, t, QStringLiteral("T222ai_G1"), QStringLiteral("T222ai_G2"),
                GraphStatsAndSurfaceFit::TTestTwoSample, 0.0,
                GraphStatsAndSurfaceFit::TailTwoSided, 0.05, false);
        CHECK222(tRes.valid && std::isfinite(tRes.dfWelch) && tRes.dfWelch > 0.0
                         && std::isfinite(tRes.fVariance) && std::fabs(tRes.fVariance - 0.25) < 1e-3,
                 "222ai: runTTest with tiny SD must preserve Welch df and F variance ratio");

        const auto oRes = GraphStatsAndSurfaceFit::runOutlierTest(
                &app, t, QStringLiteral("T222ai_Big"), 0, 0.05, 1, false);
        CHECK222(oRes.valid && std::isfinite(oRes.testStatistic) && oRes.testStatistic > 1.0,
                 "222ai: runOutlierTest on 1e200..1e201 must yield finite positive Grubbs G");
    }

    // 222aj: boltzmann_d NaN on non-finite, FFT tiny sampling, extreme-finite bar/hist/pie/MatrixData
    {
        double xs[2] = { 0.0, 1.0 };
        double ys[2] = { 1.0, 2.0 };
        double sig[2] = { 1.0, 1.0 };
        FitData fd{};
        fd.n = 2;
        fd.p = 4;
        fd.X = xs;
        fd.Y = ys;
        fd.sigma = sig;
        gsl_vector *p = gsl_vector_alloc(4);
        gsl_vector_set(p, 0, std::numeric_limits<double>::infinity());
        gsl_vector_set(p, 1, 2.0);
        gsl_vector_set(p, 2, 0.0);
        gsl_vector_set(p, 3, 1.0);
        const double bVal = boltzmann_d(p, &fd);
        gsl_vector_free(p);
        CHECK222(std::isnan(bVal), "222aj: boltzmann_d must return NaN for non-finite params");

        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tFft = app.newTable(QStringLiteral("T222ajFft"), 8, 2);
        for (int r = 0; r < 8; ++r) {
            tFft->setCell(r, 0, double(r));
            tFft->setCell(r, 1, std::sin(double(r)));
        }
        FFT *fft = new FFT(&app, tFft, tFft->colName(1));
        fft->setSampling(1e-310);
        fft->run();
        const bool fftErr = fft->error();
        delete fft;
        CHECK222(fftErr, "222aj: FFT with d_sampling=1e-310 must fail cleanly");

        Table *tBar = app.newTable(QStringLiteral("T222ajBar"), 2, 3);
        tBar->setCell(0, 0, 1.0);
        tBar->setCell(1, 0, 2.0);
        tBar->setCell(0, 1, 1e308);
        tBar->setCell(1, 1, 1e308);
        tBar->setCell(0, 2, 1e308);
        tBar->setCell(1, 2, 1e308);
        MultiLayer *ml = app.newGraph();
        CHECK222(ml && ml->activeGraph(), "222aj: bar graph created");
        Graph *g = ml->activeGraph();
        QwtBarCurve *b1 = new QwtBarCurve(QwtBarCurve::Vertical, tBar, tBar->colName(0),
                                          tBar->colName(1), 0, 1);
        QwtBarCurve *b2 = new QwtBarCurve(QwtBarCurve::Vertical, tBar, tBar->colName(0),
                                          tBar->colName(2), 0, 1);
        b1->setStackMode(QwtBarCurve::StackPercent100, false);
        b2->setStackMode(QwtBarCurve::StackPercent100, false);
        g->insertPlotItem(b1, Graph::VerticalBars);
        g->insertPlotItem(b2, Graph::VerticalBars);
        b1->loadData();
        b2->loadData();
        double baseV = 0.0, topV = 0.0;
        const bool okStack = b2->stackedValueRange(0, baseV, topV);
        CHECK222(okStack && std::isfinite(baseV) && std::isfinite(topV)
                         && std::fabs(baseV - 50.0) < 1e-6 && std::fabs(topV - 100.0) < 1e-6,
                 "222aj: StackPercent100 on 1e308 bars must yield 50..100");

        QwtHistogram *hist = new QwtHistogram(tBar, tBar->colName(1), 0, 1);
        hist->setBinning(false, 1e308, -1e308, 1e308);
        hist->initData(QVector<double>() << -1e308 << 1e308, 2);
        delete hist;

        QImage img(120, 120, QImage::Format_ARGB32);
        img.fill(Qt::white);
        QPainter painter(&img);
        QwtScaleMap xMap, yMap;
        xMap.setScaleInterval(-10.0, 10.0);
        xMap.setPaintInterval(0.0, 120.0);
        yMap.setScaleInterval(-10.0, 10.0);
        yMap.setPaintInterval(120.0, 0.0);
        QwtPieCurve *pie = new QwtPieCurve(tBar, tBar->colName(1), 0, 1);
        pie->loadData();
        static_cast<QwtPlotCurve *>(pie)->draw(&painter, xMap, yMap, 0, 1);
        delete pie;

        Matrix *mat = app.newMatrix(QStringLiteral("M222aj"), 2, 2);
        mat->setCell(0, 0, 1.0);
        mat->setCell(0, 1, 2.0);
        mat->setCell(1, 0, 3.0);
        mat->setCell(1, 1, 4.0);
        mat->setCoordinates(-1e308, 1e308, -1e308, 1e308);
        MatrixData md(mat);
        const double mv = md.value(0.0, 0.0);
        CHECK222(std::isfinite(mv), "222aj: MatrixData::value at +/-1e308 must remain finite");
    }

    // 222ak: SettingsTransfer::importFromIni returns -1 when preset write fails despite n > 0
    {
        QTemporaryDir td;
        CHECK222(td.isValid(), "222ak: temp dir created");
        const QString presetPath = MultiLayer::userStylePresetsFilePath();
        CHECK222(!presetPath.isEmpty(), "222ak: preset path must not be empty");
        const bool presetExisted = QFileInfo::exists(presetPath);
        QByteArray backupPreset;
        if (presetExisted && QFileInfo(presetPath).isFile()) {
            QFile bf(presetPath);
            if (bf.open(QIODevice::ReadOnly))
                backupPreset = bf.readAll();
            QFile::remove(presetPath);
        }
        const bool createdBlockerDir = QDir().mkpath(presetPath);
        CHECK222(createdBlockerDir && QFileInfo(presetPath).isDir(),
                 "222ak: blocker dir created at presetPath");

        const QString iniPath = td.filePath(QStringLiteral("import_fail.ini"));
        {
            QSettings out(iniPath, QSettings::IniFormat);
            out.setValue(QStringLiteral("General/Test222akKey"), QStringLiteral("val"));
            out.setValue(QStringLiteral("GraphStylePresets/JsonBase64"),
                         QString::fromLatin1(QByteArray("{\"version\":1,\"presets\":[]}").toBase64()));
            out.sync();
        }
        QString err;
        const int rc = SettingsTransfer::importFromIni(
                ApplicationWindow::getSettings(), iniPath, &err);
        QDir(presetPath).removeRecursively();
        if (presetExisted && !backupPreset.isEmpty()) {
            QFile bf(presetPath);
            if (bf.open(QIODevice::WriteOnly))
                bf.write(backupPreset);
        }
        CHECK222(rc == -1 && !err.isEmpty(),
                 "222ak: importFromIni must return -1 with error when preset save fails despite n > 0");
    }

    // 222al: PythonAutomationServer handleRpcLine batch cap, smooth window cap, inset rel_w, CSV disambiguation
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        PythonAutomationServer srv(&app);

        QJsonArray batch;
        for (int i = 0; i < 1001; ++i) {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = i + 1;
            req[QStringLiteral("method")] = QStringLiteral("app.ping");
            batch.append(req);
        }
        const QByteArray batchReply = srv.handleRpcLine(
                QJsonDocument(batch).toJson(QJsonDocument::Compact));
        const QJsonObject batchObj = QJsonDocument::fromJson(batchReply).object();
        CHECK222(batchObj.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                         == -32600,
                 "222al: batch > 1000 items must return -32600");

        Table *tCon = app.newTable(QStringLiteral("CON"), 5, 2);
        Table *tUCon = app.newTable(QStringLiteral("_CON"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            tCon->setCell(r, 0, double(r));
            tCon->setCell(r, 1, double(r + 1));
            tUCon->setCell(r, 0, double(r));
            tUCon->setCell(r, 1, double(r + 2));
        }
        MultiLayer *ml = app.multilayerPlot(tCon, QStringList() << tCon->colName(1), Graph::Line);
        CHECK222(ml && ml->activeGraph(), "222al: plot created");
        ml->activeGraph()->insertCurve(tUCon, tUCon->colName(1), Graph::Line);

        auto callRpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = 1;
            req[QStringLiteral("method")] = method;
            req[QStringLiteral("params")] = params;
            const QByteArray resp = srv.handleRpcLine(
                    QJsonDocument(req).toJson(QJsonDocument::Compact));
            return QJsonDocument::fromJson(resp).object();
        };

        QJsonObject smParams;
        smParams[QStringLiteral("graph")] = ml->name();
        smParams[QStringLiteral("window")] = 100000;
        const QJsonObject smResp = callRpc(QStringLiteral("signal.smooth"), smParams);
        CHECK222(smResp.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                         == -32602,
                 "222al: signal.smooth window=100000 must return -32602");

        QJsonObject inParams;
        inParams[QStringLiteral("graph")] = ml->name();
        inParams[QStringLiteral("rel_w")] = QStringLiteral("bad");
        const QJsonObject inResp = callRpc(QStringLiteral("graph.add_inset_layer"), inParams);
        CHECK222(inResp.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                         == -32602,
                 "222al: graph.add_inset_layer rel_w='bad' must return -32602");

        QTemporaryDir td;
        CHECK222(td.isValid(), "222al: temp dir created");
        const QString pyPath = td.filePath(QStringLiteral("out.py"));
        QJsonObject pyParams;
        pyParams[QStringLiteral("graph")] = ml->name();
        pyParams[QStringLiteral("embed_data")] = QStringLiteral("csv");
        pyParams[QStringLiteral("path")] = pyPath;
        const QJsonObject pyResp = callRpc(QStringLiteral("graph.to_python"), pyParams);
        CHECK222(pyResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(),
                 "222al: graph.to_python succeeded");
        const QStringList csvFiles = QDir(td.path()).entryList(QStringList() << QStringLiteral("*.csv"),
                                                               QDir::Files);
        CHECK222(csvFiles.size() == 2,
                 "222al: CON and _CON CSV sidecars must be disambiguated into 2 files");
    }

    // 222am: path-qualified 2-arg Cell(1, "T2/B") / cell(1, "T1/A") cross-table cycle detected
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t1 = app.newTable(QStringLiteral("CycT1"), 2, 1);
        Table *t2 = app.newTable(QStringLiteral("CycT2"), 2, 1);
        t1->setColName(0, QStringLiteral("A"));
        t2->setColName(0, QStringLiteral("A"));
        t1->setCell(0, 0, 1.0);
        t2->setCell(0, 0, 2.0);
        t1->setCommand(0, QStringLiteral("Cell(1, \"CycT2/A\") + 1"));
        t2->setCommand(0, QStringLiteral("cell(1, \"CycT1/A\") + 1"));
        t1->recalculateFormulaColumnsChecked(QVector<int>() << 0);
        const bool t1Err = t1->formulaErrorColumns().contains(0);
        const bool t2Err = t2->formulaErrorColumns().contains(0);
        CHECK222(t1Err || t2Err,
                 "222am: path-qualified 2-arg Cell/cell same-index cross-table cycle must be flagged");
    }

    // 222an: SettingsTransfer::importFromIni does not persist regular keys when preset save fails
    {
        QTemporaryDir td;
        CHECK222(td.isValid(), "222an: temp dir created");
        const QString presetPath = MultiLayer::userStylePresetsFilePath();
        CHECK222(!presetPath.isEmpty(), "222an: preset path must not be empty");
        const bool presetExisted = QFileInfo::exists(presetPath);
        QByteArray backupPreset;
        if (presetExisted && QFileInfo(presetPath).isFile()) {
            QFile bf(presetPath);
            if (bf.open(QIODevice::ReadOnly))
                backupPreset = bf.readAll();
            QFile::remove(presetPath);
        }
        CHECK222(QDir().mkpath(presetPath) && QFileInfo(presetPath).isDir(),
                 "222an: blocker dir created");

        QSettings &dst = ApplicationWindow::getSettings();
        const QString probeKey = QStringLiteral("General/Test222anAtomicKey");
        dst.remove(probeKey);
        dst.sync();

        const QString iniPath = td.filePath(QStringLiteral("atomic_fail.ini"));
        {
            QSettings out(iniPath, QSettings::IniFormat);
            out.setValue(probeKey, QStringLiteral("should_not_persist"));
            out.setValue(QStringLiteral("GraphStylePresets/JsonBase64"),
                         QString::fromLatin1(QByteArray("{\"version\":1,\"presets\":[]}").toBase64()));
            out.sync();
        }
        QString err;
        const int rc = SettingsTransfer::importFromIni(dst, iniPath, &err);
        dst.sync();
        const bool leaked = dst.contains(probeKey);
        dst.remove(probeKey);
        dst.sync();
        QDir(presetPath).removeRecursively();
        if (presetExisted && !backupPreset.isEmpty()) {
            QFile bf(presetPath);
            if (bf.open(QIODevice::WriteOnly))
                bf.write(backupPreset);
        }
        CHECK222(rc == -1 && !leaked,
                 "222an: importFromIni must not persist regular keys when preset save fails");
    }

    // 222ao: RenameWindowDialog unchanged accept closes without marking clean project modified
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = app.newTable(QStringLiteral("T222ao"), 2, 2);
        app.savedProject();
        CHECK222(app.saved, "222ao: project starts clean");
        RenameWindowDialog *dlg = new RenameWindowDialog(&app);
        dlg->setWidget(t);
        dlg->accept();
        CHECK222(app.saved, "222ao: unchanged RenameWindowDialog::accept must keep project saved");
        delete dlg;
    }

    // 222ap: app.open_project failure on corrupt/missing file keeps dirty workspace modified
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = app.newTable(QStringLiteral("DirtyTbl"), 2, 2);
        t->setCell(0, 0, 42.0);
        app.modifiedProject();
        CHECK222(!app.saved, "222ap: workspace starts modified");
        PythonAutomationServer srv(&app);
        QJsonObject params;
        params[QStringLiteral("path")] = QStringLiteral("/nonexistent_dir_222ap/missing.sciprj");
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = 1;
        req[QStringLiteral("method")] = QStringLiteral("app.open_project");
        req[QStringLiteral("params")] = params;
        const QByteArray resp = srv.handleRpcLine(
                QJsonDocument(req).toJson(QJsonDocument::Compact));
        const QJsonObject obj = QJsonDocument::fromJson(resp).object();
        CHECK222(obj.contains(QStringLiteral("error")) && !app.saved,
                 "222ap: failed app.open_project must return error and keep dirty workspace modified");
    }

    // 222aq: inserting a column in table "T/Y" updates column__("T\/Y", 2) -> column__("T\/Y", 3)
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *tTarget = app.newTable(QStringLiteral("T/Y"), 3, 3);
        tTarget->setColName(0, QStringLiteral("A"));
        tTarget->setColName(1, QStringLiteral("B"));
        tTarget->setColName(2, QStringLiteral("C"));
        Table *tRef = app.newTable(QStringLiteral("Ref222aq"), 3, 1);
        tRef->setColName(0, QStringLiteral("Out"));
        tRef->setCommand(0, QStringLiteral("column__(\"T\\/Y\", 2)"));
        tTarget->d_future_table->insertColumns(
                1, { new Column(QStringLiteral("Ins"), SciDAVis::ColumnMode::Numeric) });
        const QString updated = tRef->d_future_table->column(0)->formula(0);
        CHECK222(updated.contains(QStringLiteral("column__(\"T\\/Y\", 3)")),
                 "222aq: insertColumns on T/Y must update column__(\"T\\/Y\", 2) to 3");
    }

    // 222ar: runTTest with constant group 2 (sd2 == 0, sd1 > 0) reports inf F and p = 0.0
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = app.newTable(QStringLiteral("T222ar"), 3, 2);
        t->setColName(0, QStringLiteral("Var"));
        t->setColName(1, QStringLiteral("Const"));
        t->setCell(0, 0, 10.0);
        t->setCell(1, 0, 20.0);
        t->setCell(2, 0, 30.0);
        t->setCell(0, 1, 10.0);
        t->setCell(1, 1, 10.0);
        t->setCell(2, 1, 10.0);
        const auto res = GraphStatsAndSurfaceFit::runTTest(
                &app, t, QStringLiteral("T222ar_Var"), QStringLiteral("T222ar_Const"),
                GraphStatsAndSurfaceFit::TTestTwoSample, 0.0,
                GraphStatsAndSurfaceFit::TailTwoSided, 0.05, false);
        CHECK222(res.valid && !std::isfinite(res.fVariance) && res.fVariance > 0.0
                         && res.pVariance == 0.0,
                 "222ar: runTTest with sd1>0, sd2==0 must report +inf F and p=0.0");
    }

    // 222as: project file lock/watcher re-acquired on rollback and released on app.new_project
    {
        QTemporaryDir tmpDir;
        CHECK222(tmpDir.isValid(), "222as: temp dir valid");

        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = app.newTable(QStringLiteral("T222as"), 2, 2);
        t->setCell(0, 0, 42.0);

        PythonAutomationServer srv(&app);
        const QString origPath = tmpDir.filePath(QStringLiteral("orig222as.sciprj"));
        QJsonObject saveReq;
        saveReq[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        saveReq[QStringLiteral("id")] = 1;
        saveReq[QStringLiteral("method")] = QStringLiteral("app.save_project");
        QJsonObject saveParams;
        saveParams[QStringLiteral("path")] = origPath;
        saveReq[QStringLiteral("params")] = saveParams;
        const QJsonObject saveResp = QJsonDocument::fromJson(
                                             srv.handleRpcLine(QJsonDocument(saveReq).toJson(
                                                     QJsonDocument::Compact)))
                                             .object();
        CHECK222(!saveResp.contains(QStringLiteral("error")) && QFileInfo::exists(origPath),
                 "222as: app.save_project must succeed");

        auto isLockHeld = [&](const QString &projPath) -> bool {
            QLockFile probe(app.projectLockFilePath(projPath));
            probe.setStaleLockTime(0);
            if (probe.tryLock(20)) {
                probe.unlock();
                return false;
            }
            return true;
        };
        CHECK222(isLockHeld(origPath), "222as: save_project must hold lock on origPath");

        t->setCell(0, 0, 999.0);
        app.modifiedProject();

        const QString corruptPath = tmpDir.filePath(QStringLiteral("corrupt222as.sciprj"));
        QFile cf(corruptPath);
        CHECK222(cf.open(QIODevice::WriteOnly | QIODevice::Truncate),
                 "222as: corrupt project file created");
        cf.write("ToriGraph 020000 PROJECT FILE\n<scripting-lang>\tmuParser\n"
                 "<windows>\t3\n<table>\n");
        cf.close();

        QJsonObject openReq;
        openReq[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        openReq[QStringLiteral("id")] = 2;
        openReq[QStringLiteral("method")] = QStringLiteral("app.open_project");
        QJsonObject openParams;
        openParams[QStringLiteral("path")] = corruptPath;
        openParams[QStringLiteral("force")] = true;
        openReq[QStringLiteral("params")] = openParams;
        const QJsonObject openResp = QJsonDocument::fromJson(
                                             srv.handleRpcLine(QJsonDocument(openReq).toJson(
                                                     QJsonDocument::Compact)))
                                             .object();
        Table *tRestored = app.table(QStringLiteral("T222as"));
        CHECK222(openResp.contains(QStringLiteral("error")) && app.projectname == origPath
                         && !app.saved && tRestored
                         && std::abs(tRestored->cell(0, 0) - 999.0) < 1e-9,
                 "222as: failed open_project must restore origPath, dirty flag, and cell value");
        CHECK222(isLockHeld(origPath),
                 "222as: rollback must re-acquire lock on origPath");
        CHECK222(!isLockHeld(corruptPath),
                 "222as: failed open_project must not leak lock on corruptPath");

        QJsonObject newReq;
        newReq[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        newReq[QStringLiteral("id")] = 3;
        newReq[QStringLiteral("method")] = QStringLiteral("app.new_project");
        QJsonObject newParams;
        newParams[QStringLiteral("force")] = true;
        newReq[QStringLiteral("params")] = newParams;
        const QJsonObject newResp = QJsonDocument::fromJson(
                                            srv.handleRpcLine(QJsonDocument(newReq).toJson(
                                                    QJsonDocument::Compact)))
                                            .object();
        CHECK222(!newResp.contains(QStringLiteral("error"))
                         && app.projectname == QStringLiteral("untitled"),
                 "222as: app.new_project must reset projectname to untitled");
        CHECK222(!isLockHeld(origPath),
                 "222as: app.new_project must release lock on origPath");
    }

    return 0;
}

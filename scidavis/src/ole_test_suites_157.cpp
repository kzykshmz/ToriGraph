#include "ole_test_common.h"

#include "Differentiation.h"
#include "Fit.h"
#include "FitDialog.h"
#include "GraphStatsAndSurfaceFit.h"
#include "Integration.h"
#include "Interpolation.h"
#include "InterpolationDialog.h"
#include "MultiPeakFit.h"
#include "PolynomFitDialog.h"
#include "PolynomialFit.h"
#include "RecalcEngine.h"
#include "SmoothCurveDialog.h"
#include "SmoothFilter.h"
#include "Table.h"
#include "future/core/column/Column.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 157: Wave 4 OriginPro GUI parity (A-04 t-Test, A-05 NLFit, A-10/C-59
//            X-Function & natural range rounding, A-11/B-103 workbook sheets,
//            A-39 RecalcEngine expansion, B-74/B-79/B-80 polish)
// =============================================================================

namespace {

static void pump157(int ms = 30)
{
    QApplication::processEvents();
    if (ms > 0) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    }
    QApplication::processEvents();
}

static int countMultiLayers157(ApplicationWindow *w)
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

struct AppWinGuard157
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard157(ApplicationWindow *w) : win(w) { }
    ~AppWinGuard157()
    {
        if (!win)
            return;
        for (MyWidget *mw : win->windowsList()) {
            if (mw)
                mw->askOnCloseEvent(false);
        }
        win->close();
        delete win;
        win = nullptr;
        QApplication::processEvents();
    }
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

} // namespace

int runSuite157AnalysisRecalcParity(ApplicationWindow * /*mw*/)
{
    int fails = 0;
#define CHECK157(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[Suite 157 FAIL] " << msg << "\n";                                       \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

    struct NiPropGuard {
        QVariant prev;
        NiPropGuard() : prev(qApp->property("torigraph_noninteractive"))
        {
            qApp->setProperty("torigraph_noninteractive", true);
        }
        ~NiPropGuard() { qApp->setProperty("torigraph_noninteractive", prev); }
    } niGuard;

    // -------------------------------------------------------------------------
    // 157a (A-05, B-79): NLFit opens from unselected worksheet without temp graph,
    //                    defaults to 1-peak Gauss, auto-guesses, 1-iter & converge,
    //                    no clipped parameter table or Bootstrap button.
    // -------------------------------------------------------------------------
    {
        AppWinGuard157 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump157();

        Table *t = w->newTable(QStringLiteral("GaussSrc"), 25, 2);
        for (int r = 0; r < 25; ++r) {
            const double x = 1.23456789 + r * 0.56547331;
            const double y = 2.0 + 10.0 * std::exp(-0.5 * std::pow((x - 7.5) / 1.8, 2.0));
            t->column(0)->setValueAt(r, x);
            t->column(1)->setValueAt(r, y);
        }
        t->deselectAll();
        pump157();

        FitDialog fd(w);
        fd.setSourceTable(t);
        fd.show();
        pump157();

        CHECK157(fd.windowTitle() == QLatin1String("Nonlinear Curve Fit"),
                 "157a: EN FitDialog title should be 'Nonlinear Curve Fit', got '"
                         << fd.windowTitle().toStdString() << "'");
        CHECK157(countMultiLayers157(w) == 0,
                 "157a: opening NLFit from unselected table must not create temporary MultiLayer");

        auto *peaksSpin = fd.findChild<QSpinBox *>(QStringLiteral("fitPolynomOrderSpin"));
        CHECK157(peaksSpin && peaksSpin->value() == 1,
                 "157a: default peak count should be 1 (not 2)");

        fd.showFitPage();
        pump157();

        auto *paramsTbl = fd.findChild<QTableWidget *>(QStringLiteral("fitParamsTable"));
        auto *bootBtn = fd.findChild<QPushButton *>(QStringLiteral("fitBootstrapButton"));
        auto *convBtn = fd.findChild<QPushButton *>(QStringLiteral("fitConvergeButton"));
        CHECK157(paramsTbl && paramsTbl->height() >= 140,
                 "157a: fitParamsTable height must stay >= 140 without clipping");
        CHECK157(bootBtn && bootBtn->isVisible() && bootBtn->width() >= bootBtn->sizeHint().width() - 4,
                 "157a: Bootstrap CI button must not be clipped");
        CHECK157(convBtn && convBtn->text().contains(QLatin1String("Fit until Converged")),
                 "157a: Fit button should read 'Fit until Converged'");

        // Single iteration step then fit until converged (no temp graph created)
        fd.fitOneIteration();
        pump157();
        CHECK157(countMultiLayers157(w) == 0,
                 "157a: 1 Iteration on worksheet must not create temp graph");

        fd.accept();
        pump157();
        CHECK157(countMultiLayers157(w) == 0,
                 "157a: Converged fit on worksheet with Plot unchecked must not create graph");

        WorkbookManager *wm = WorkbookManager::instance(w);
        const QString bk = wm ? wm->bookOf(t) : QString();
        Table *nlSheet = nullptr;
        if (!bk.isEmpty()) {
            for (Table *sh : wm->sheets(bk)) {
                if (wm->sheetDisplayLabel(sh).startsWith(QLatin1String("FitNL"))) {
                    nlSheet = sh;
                    break;
                }
            }
        }
        CHECK157(nlSheet != nullptr,
                 "157a: worksheet NLFit should output FitNL1 sheet into source workbook");
        if (nlSheet) {
            double r2Val = -1.0;
            double xcVal = 0.0;
            for (int r = 0; r < nlSheet->numRows(); ++r) {
                const QString lbl = nlSheet->column(0)->textAt(r);
                if (lbl.contains(QLatin1String("xc"), Qt::CaseInsensitive))
                    xcVal = nlSheet->column(1)->valueAt(r);
                if (lbl.contains(QLatin1String("R^2"), Qt::CaseInsensitive))
                    r2Val = nlSheet->column(1)->valueAt(r);
            }
            CHECK157(std::isfinite(r2Val) && r2Val > 0.99,
                     "157a: worksheet NLFit must actually run solver and converge (R^2=" << r2Val
                                                                                         << ")");
            CHECK157(std::abs(xcVal - 7.5) < 0.2,
                     "157a: worksheet NLFit peak center should converge near 7.5 (got " << xcVal
                                                                                       << ")");
        }

        // B-79: 1-peak MultiPeakFit uses model name ('Gauss') and 0 auxiliary curves
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            MultiPeakFit mpf(w, g, MultiPeakFit::Gauss, 1);
            CHECK157(mpf.objectName() == QLatin1String("Gauss"),
                     "157a B-79: 1-peak MultiPeakFit objectName should be 'Gauss', got '"
                             << mpf.objectName().toStdString() << "'");
            mpf.enablePeakCurves(true);
            mpf.setDataFromCurve(g->analysableCurvesList().first());
            mpf.guessInitialValues();
            mpf.fit();
            CHECK157(g->curves() == 2,
                     "157a B-79: 1-peak MultiPeakFit must not create redundant peak curves (expected 2, got "
                             << g->curves() << ")");
        }
    }

    // -------------------------------------------------------------------------
    // 157b (C-59, A-10, A-11, B-103): Natural rounding + exact edge retention +
    //       X-Function dialogs + workbook sheets + DateTime X + Integration
    //       default non-overlay + ColStats sheet
    // -------------------------------------------------------------------------
    {
        CHECK157(RecalcManager::formatNaturalRangeBound(14.8059273422562, 13.0)
                         == QLatin1String("14.8059"),
                 "157b C-59: natural bound formatting mismatch: '"
                         << RecalcManager::formatNaturalRangeBound(14.8059273422562, 13.0)
                                    .toStdString()
                         << "'");

        AppWinGuard157 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump157();

        Table *t = w->newTable(QStringLiteral("XFnData"), 12, 2);
        const double xEdgeLo = 1.23456789012345;
        const double xEdgeHi = 14.8059273422562;
        for (int r = 0; r < 12; ++r) {
            const double frac = double(r) / 11.0;
            const double x = xEdgeLo + frac * (xEdgeHi - xEdgeLo);
            t->column(0)->setValueAt(r, x);
            t->column(1)->setValueAt(r, 2.5 * x + 1.0);
        }

        // LinearFitXDialog from Table + check theme combo width not clipped in EN/JA (#289)
        {
            LinearFitXDialog dlg(w, nullptr, t, w);
            dlg.show();
            pump157();
            auto *toEd = dlg.findChild<QLineEdit *>(QStringLiteral("xfToEdit_LinearFit"));
            CHECK157(toEd && toEd->text() == QLatin1String("14.8059"),
                     "157b C-59: LinearFitXDialog ToX displayed '"
                             << (toEd ? toEd->text().toStdString() : "") << "'");
            auto *themeCb = dlg.findChild<QComboBox *>(QStringLiteral("xfThemeCombo_LinearFit"));
            CHECK157(themeCb && themeCb->width() >= 190
                             && themeCb->fontMetrics().horizontalAdvance(themeCb->currentText()) + 55
                                     <= themeCb->width(),
                     "157b A-10: xfThemeCombo_LinearFit width (" << (themeCb ? themeCb->width() : 0)
                                                                 << ") must fit '<Dialog Default>'");
            dlg.accept();
        }
        CHECK157(RecalcManager::lastAnalysisToolId() == QLatin1String("LinearFit"),
                 "157b A-10: lastAnalysisToolId should be LinearFit");
        CHECK157(countMultiLayers157(w) == 0,
                 "157b A-11: LinearFitXDialog from table must not plot temp graph");

        // PolynomFitDialog, SmoothCurveDialog, InterpolationDialog, IntegrationXDialog, DifferentiationXDialog
        {
            PolynomFitDialog pd(w);
            pd.setSourceTable(t);
            pd.accept();

            SmoothCurveDialog sd(SmoothFilter::SavitzkyGolay, w);
            sd.setSourceTable(t);
            sd.accept();

            InterpolationDialog id(w);
            id.setSourceTable(t);
            id.accept();

            IntegrationXDialog intd(w, nullptr, t, w);
            intd.accept();

            DifferentiationXDialog diffd(w, nullptr, t, w);
            diffd.accept();
        }

        WorkbookManager *wm = WorkbookManager::instance(w);
        const QString bk = wm ? wm->bookOf(t) : QString();
        CHECK157(!bk.isEmpty() && wm->sheets(bk).size() >= 7,
                 "157b A-11: expected >=7 sheets (data + 6 analyses), got "
                         << (wm ? wm->sheets(bk).size() : 0));
        if (!bk.isEmpty()) {
            bool sawFitLinear = false, sawSmooth = false, sawIntegrate = false;
            for (Table *sh : wm->sheets(bk)) {
                const QString lbl = wm->sheetDisplayLabel(sh);
                if (lbl.startsWith(QLatin1String("FitLinear")))
                    sawFitLinear = true;
                if (lbl.startsWith(QLatin1String("Smooth"))) {
                    sawSmooth = true;
                    CHECK157(sh->colLabel(0) == QLatin1String("A")
                                     && sh->colLabel(1) == QLatin1String("B"),
                             "157b B-103: Smooth sheet columns should have short names A/B (got '"
                                     << sh->colLabel(0).toStdString() << "', '"
                                     << sh->colLabel(1).toStdString() << "')");
                }
                if (lbl.startsWith(QLatin1String("Integrate")))
                    sawIntegrate = true;
            }
            CHECK157(sawFitLinear && sawSmooth && sawIntegrate,
                     "157b A-11: expected FitLinear*, Smooth*, Integrate* sheets in source workbook");
        }

        // DateTime X preservation (B-103)
        Table *dtTbl = w->newTable(QStringLiteral("DateSrc"), 8, 2);
        dtTbl->setColumnType(0, SciDAVis::ColumnMode::DateTime);
        for (int r = 0; r < 8; ++r) {
            dtTbl->column(0)->setDateTimeAt(
                    r, QDateTime(QDate(2026, 1, 1 + r), QTime(12, 0), Qt::UTC));
            dtTbl->column(1)->setValueAt(r, 10.0 + r * 2.0 + (r % 2 == 0 ? 0.5 : -0.5));
        }
        {
            SmoothCurveDialog sd(SmoothFilter::Average, w);
            sd.setSourceTable(dtTbl);
            sd.accept();
        }
        const QString dtBk = wm ? wm->bookOf(dtTbl) : QString();
        bool dtPreserved = false;
        if (!dtBk.isEmpty()) {
            for (Table *sh : wm->sheets(dtBk)) {
                if (wm->sheetDisplayLabel(sh).startsWith(QLatin1String("Smooth"))) {
                    dtPreserved = (sh->column(0)->columnMode() == SciDAVis::ColumnMode::DateTime);
                }
            }
        }
        CHECK157(dtPreserved, "157b B-103: Smooth output must preserve DateTime mode on X column");

        // IntegrationXDialog on Graph does NOT overlay result curve by default
        MultiLayer *mlInt = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        Graph *gInt = mlInt ? mlInt->activeGraph() : nullptr;
        if (gInt) {
            CHECK157(gInt->curves() == 1, "157b: baseline graph should have 1 curve");
            IntegrationXDialog intG(w, gInt, nullptr, w);
            auto *plotChk = intG.findChild<QCheckBox *>(QStringLiteral("xfPlotResultCheck_Integrate"));
            CHECK157(plotChk && !plotChk->isChecked(),
                     "157b A-11: IntegrationXDialog plot curve checkbox should default to false");
            intG.accept();
            CHECK157(gInt->curves() == 1,
                     "157b A-11: IntegrationXDialog default accept must not overlay integral curve");
        }

        // ColStats workbook sheet
        w->activateSubWindow(t);
        t->setCellsSelected(0, 1, t->numRows() - 1, 1);
        w->showColStatistics();
        bool sawColStats = false;
        if (!bk.isEmpty()) {
            for (Table *sh : wm->sheets(bk)) {
                if (wm->sheetDisplayLabel(sh).startsWith(QLatin1String("ColStats"))) {
                    sawColStats = true;
                    CHECK157(sh->colLabel(0) == QLatin1String("A"),
                             "157b B-103: ColStats sheet should have Origin short name 'A' (got '"
                                     << sh->colLabel(0).toStdString() << "')");
                }
            }
        }
        CHECK157(sawColStats, "157b A-11: showColStatistics should output ColStats1 sheet in OriginPro mode");

        // A-39: Graphless LinearFitXDialog in Auto mode auto-recalculates cleanly;
        //       Manual defers until recalculateAll(); Disabled/None marks [Stale] once.
        Table *linSheet = nullptr;
        for (Table *sh : wm->sheets(bk)) {
            if (wm->sheetDisplayLabel(sh).startsWith(QLatin1String("FitLinear"))) {
                linSheet = sh;
                break;
            }
        }
        CHECK157(linSheet != nullptr, "157b A-39: expected FitLinear sheet");
        const double initSlope = linSheet ? linSheet->cell(1, 1) : 0.0;
        t->column(1)->setValueAt(0, t->column(1)->valueAt(0) + 5.0);
        pump157();
        CHECK157(linSheet && std::abs(linSheet->cell(1, 1) - initSlope) > 1e-4
                         && !linSheet->windowLabel().contains(QLatin1String("[Stale")),
                 "157b A-39: Auto FitLinear worksheet output should auto-recalculate without [Stale] "
                 "(oldSlope="
                         << initSlope
                         << ", newSlope=" << (linSheet ? linSheet->cell(1, 1) : 0.0)
                         << ", label='"
                         << (linSheet ? linSheet->windowLabel().toStdString() : "") << "')");

        // Manual mode defers recalculation until recalculateAll()
        Table *manSheet = nullptr;
        {
            LinearFitXDialog dlgMan(w, nullptr, t, w);
            QVariantMap ms = dlgMan.currentSettings();
            ms[QStringLiteral("recalcMode")] = int(RecalcManager::Manual);
            ms[QStringLiteral("plotResult")] = false;
            dlgMan.applySettings(ms);
            dlgMan.accept();
            pump157();
        }
        for (Table *sh : wm->sheets(bk)) {
            if (sh != linSheet && wm->sheetDisplayLabel(sh).startsWith(QLatin1String("FitLinear"))) {
                manSheet = sh;
                break;
            }
        }
        CHECK157(manSheet != nullptr, "157b A-39: expected Manual FitLinear sheet");
        const double manSlopeBefore = manSheet ? manSheet->cell(1, 1) : 0.0;
        t->column(1)->setValueAt(0, t->column(1)->valueAt(0) + 5.0);
        pump157();
        RecalcManager *wsMgr = RecalcManager::instance(w);
        CHECK157(wsMgr && wsMgr->hasDirtyLinks(nullptr) && manSheet
                         && std::abs(manSheet->cell(1, 1) - manSlopeBefore) < 1e-9,
                 "157b A-39: Manual FitLinear should mark dirty without auto-updating");
        if (wsMgr) {
            wsMgr->recalculateAll();
            pump157();
        }
        CHECK157(manSheet && std::abs(manSheet->cell(1, 1) - manSlopeBefore) > 1e-4
                         && !manSheet->windowLabel().contains(QLatin1String("[Stale")),
                 "157b A-39: Manual FitLinear should update after recalculateAll()");

        // Disabled/None mode marks [Stale - ...] exactly once across multiple edits
        Table *staticSheet = nullptr;
        {
            LinearFitXDialog dlgStatic(w, nullptr, t, w);
            QVariantMap ss = dlgStatic.currentSettings();
            ss[QStringLiteral("recalcMode")] = int(RecalcManager::Disabled);
            ss[QStringLiteral("plotResult")] = false;
            dlgStatic.applySettings(ss);
            dlgStatic.accept();
            pump157();
        }
        for (Table *sh : wm->sheets(bk)) {
            if (sh != linSheet && sh != manSheet
                && wm->sheetDisplayLabel(sh).startsWith(QLatin1String("FitLinear"))) {
                staticSheet = sh;
                break;
            }
        }
        t->column(1)->setValueAt(0, t->column(1)->valueAt(0) + 1.0);
        t->column(1)->setValueAt(1, t->column(1)->valueAt(1) + 1.0);
        pump157();
        CHECK157(staticSheet && staticSheet->windowLabel().contains(QLatin1String("[Stale"))
                         && staticSheet->windowLabel().count(QLatin1String("[Stale")) == 1,
                 "157b A-39: Disabled FitLinear worksheet output should be marked [Stale once on edit "
                 "(label='"
                         << (staticSheet ? staticSheet->windowLabel().toStdString() : "") << "')");
    }

    // -------------------------------------------------------------------------
    // 157c (A-39): RecalcEngine Auto & Manual recalculation across ops
    // -------------------------------------------------------------------------
    {
        AppWinGuard157 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        RecalcManager *mgr = RecalcManager::instance(w);
        mgr->setRecalcMode(RecalcManager::Auto);

        Table *t = w->newTable(QStringLiteral("RecalcTbl"), 12, 2);
        for (int r = 0; r < 12; ++r) {
            t->column(0)->setValueAt(r, double(r));
            t->column(1)->setValueAt(r, 2.0 * r + 1.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK157(g != nullptr, "157c: graph required");
        if (g) {
            {
                PolynomFitDialog pd(w);
                pd.setGraph(g);
                pd.accept();
            }
            CHECK157(mgr->activeLinkCount(g) == 1,
                     "157c: expected 1 link after PolyFit, got " << mgr->activeLinkCount(g));
            {
                SmoothCurveDialog sd(SmoothFilter::Average, w);
                sd.setGraph(g);
                sd.accept();
            }
            CHECK157(mgr->activeLinkCount(g) == 2,
                     "157c: expected 2 links after Smooth, got " << mgr->activeLinkCount(g));
            {
                InterpolationDialog id(w);
                id.setGraph(g);
                id.accept();
            }
            CHECK157(mgr->activeLinkCount(g) == 3,
                     "157c: expected 3 links after Interpolate, got " << mgr->activeLinkCount(g));
            {
                DifferentiationXDialog dd(w, g, nullptr, w);
                dd.accept();
            }
            CHECK157(mgr->activeLinkCount(g) == 4,
                     "157c: expected 4 links after Differentiate, got " << mgr->activeLinkCount(g));
            {
                IntegrationXDialog intd(w, g, nullptr, w);
                intd.accept();
            }
            CHECK157(mgr->activeLinkCount(g) >= 5,
                     "157c A-39: expected >=5 RecalcLinks (Poly, Smooth, Interp, Diff, Integ), got "
                             << mgr->activeLinkCount(g));

            // Find Integrate sheet value before modification
            WorkbookManager *wm = WorkbookManager::instance(w);
            Table *intSheet = nullptr;
            const QString bk = wm ? wm->bookOf(t) : QString();
            for (Table *sh : wm->sheets(bk)) {
                if (wm->sheetDisplayLabel(sh).startsWith(QLatin1String("Integrate")))
                    intSheet = sh;
            }
            const double areaBefore = intSheet ? intSheet->column(1)->valueAt(0) : 0.0;

            // Auto recalc on source edit
            t->column(1)->setValueAt(6, 50.0);
            pump157();
            const double areaAfterAuto = intSheet ? intSheet->column(1)->valueAt(0) : 0.0;
            CHECK157(std::abs(areaAfterAuto - areaBefore) > 1.0,
                     "157c A-39: Auto recalc should update Integrate sheet area (before="
                             << areaBefore << ", after=" << areaAfterAuto << ")");

            // Manual recalc mode
            mgr->setRecalcMode(RecalcManager::Manual);
            t->column(1)->setValueAt(6, 100.0);
            pump157();
            CHECK157(mgr->hasDirtyLinks(g),
                     "157c A-39: Manual recalc mode should mark links dirty on source change");
            const double areaBeforeManual = intSheet ? intSheet->column(1)->valueAt(0) : 0.0;
            CHECK157(std::abs(areaBeforeManual - areaAfterAuto) < 1e-6,
                     "157c A-39: Manual mode should not recalculate until trigger");
            mgr->recalculateAll(g);
            pump157();
            const double areaAfterManual = intSheet ? intSheet->column(1)->valueAt(0) : 0.0;
            CHECK157(std::abs(areaAfterManual - areaAfterAuto) > 1.0,
                     "157c A-39: Manual recalculateAll should update Integrate sheet area");
        }
    }

    // -------------------------------------------------------------------------
    // 157d (A-04, B-80, B-74): 1-Sample, 2-Sample, Paired t-Tests, non-X auto
    //                          selection, ANOVA companion sheet, B-74 quotes
    // -------------------------------------------------------------------------
    {
        AppWinGuard157 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);

        Table *t = w->newTable(QStringLiteral("StatTbl"), 6, 3);
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        t->column(1)->setLongName(QStringLiteral("Control"));
        t->column(2)->setLongName(QStringLiteral("Treated"));
        const double xV[6] = { 1, 2, 3, 4, 5, 6 };
        const double y1[6] = { 10.2, 10.8, 10.5, 11.0, 10.4, 10.7 };
        const double y2[6] = { 14.0, 14.5, 14.2, 14.9, 14.1, 14.6 };
        for (int r = 0; r < 6; ++r) {
            t->column(0)->setValueAt(r, xV[r]);
            t->column(1)->setValueAt(r, y1[r]);
            t->column(2)->setValueAt(r, y2[r]);
        }

        const QString col1 = t->colLabel(1);
        const QString col2 = t->colLabel(2);

        // One-Sample t-Test against mean=10.0, Upper-tailed
        auto r1 = GraphStatsAndSurfaceFit::runTTest(
                w, t, col1, QString(), GraphStatsAndSurfaceFit::TTestOneSample,
                10.0, GraphStatsAndSurfaceFit::TailUpper, 0.05, true);
        CHECK157(r1.valid && r1.n1 == 6 && r1.tStudent > 3.0 && r1.pStudent < 0.01,
                 "157d A-04: One-Sample upper-tailed t-Test failed");

        // Two-Sample t-Test (Student + Welch + F-test)
        auto r2 = GraphStatsAndSurfaceFit::runTTest(
                w, t, col1, col2,
                GraphStatsAndSurfaceFit::TTestTwoSample, 0.0,
                GraphStatsAndSurfaceFit::TailTwoSided, 0.01, true);
        CHECK157(r2.valid && r2.n1 == 6 && r2.n2 == 6 && r2.pStudent < 1e-5 && r2.pWelch < 1e-5
                         && std::isfinite(r2.fVariance),
                 "157d A-04: Two-Sample t-Test failed");

        // Paired t-Test
        auto r3 = GraphStatsAndSurfaceFit::runTTest(
                w, t, col1, col2,
                GraphStatsAndSurfaceFit::TTestPaired, 0.0,
                GraphStatsAndSurfaceFit::TailLower, 0.05, true);
        CHECK157(r3.valid && r3.tStudent < -5.0 && r3.pStudent < 1e-4,
                 "157d A-04: Paired lower-tailed t-Test failed");

        // TTestDialog X-column non-selection check (via timer closing modal dialog)
        QString selectedCol1;
        QTimer::singleShot(30, [&]() {
            for (QWidget *tlw : QApplication::topLevelWidgets()) {
                if (QDialog *d = qobject_cast<QDialog *>(tlw)) {
                    if (d->objectName() == QLatin1String("TTestDialog")) {
                        if (auto *cb1 = d->findChild<QComboBox *>(QStringLiteral("TTestCol1Combo")))
                            selectedCol1 = cb1->currentText();
                        d->reject();
                    }
                }
            }
        });
        qApp->setProperty("torigraph_noninteractive", false);
        w->showOneSampleTTestDialog();
        pump157(50);
        qApp->setProperty("torigraph_noninteractive", true);
        CHECK157(!selectedCol1.isEmpty() && selectedCol1 != t->colLabel(0),
                 "157d A-04: TTestDialog must not default Column 1 to X column (got '"
                         << selectedCol1.toStdString() << "')");

        // B-80: runGroupComparisonAndAnnotate emits companion AnovaStats workbook sheet
        Table *anovaTbl = GraphStatsAndSurfaceFit::runGroupComparisonAndAnnotate(
                w, t, QStringList() << col1 << col2, nullptr);
        CHECK157(anovaTbl && anovaTbl->numRows() >= 2,
                 "157d B-80: ANOVA result table should still be valid");
        WorkbookManager *wm = WorkbookManager::instance(w);
        const QString bk = wm ? wm->bookOf(t) : QString();
        bool sawAnovaStats = false;
        if (!bk.isEmpty()) {
            for (Table *sh : wm->sheets(bk)) {
                if (wm->sheetDisplayLabel(sh).startsWith(QLatin1String("AnovaStats"))) {
                    sawAnovaStats = true;
                    CHECK157(sh->column(0)->textAt(0) == QLatin1String("Control"),
                             "157d B-80: AnovaStats sheet should display column LongName 'Control'");
                }
            }
        }
        CHECK157(sawAnovaStats,
                 "157d B-80: ANOVA should create companion AnovaStats workbook sheet");

        // B-74: Fit log output should not emit double single-quotes ''
        w->writeFitResultsToLog = true;
        LinearFit lf(w, nullptr);
        lf.setDataFromTable(t, t->colLabel(0), col1);
        lf.fit();
        const QString logTxt = w->results->toPlainText();
        CHECK157(!logTxt.isEmpty() && !logTxt.contains(QLatin1String("''")),
                 "157d B-74: fit log must not be empty or contain '' artifacts");
    }

    std::cout << "[Suite 157] Analysis / Recalc / NLFit / t-Test parity: "
              << (fails == 0 ? "PASS" : "FAIL") << " (failures=" << fails << ")\n";
    return fails;
}

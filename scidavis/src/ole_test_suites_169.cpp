#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Differentiation.h"
#include "FitDialog.h"
#include "Graph.h"
#include "PolynomialFit.h"
#include "MultiLayer.h"
#include "MultiPeakFit.h"
#include "NonLinearFit.h"
#include "PlotCurve.h"
#include "RangeSelectorTool.h"
#include "RecalcEngine.h"
#include "SmoothCurveDialog.h"
#include "SmoothFilter.h"
#include "Table.h"
#include "core/column/Column.h"
#include "table/future_Table.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QLineEdit>
#include <QSet>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <vector>

// =============================================================================
// Suite 169: recalculation links of the analysis tools (N1-01 .. N1-09)
//   a  lock badge menu changes only its own graph; the global switch keeps link modes
//   b  a second integration of the same curve keeps the first result sheet linked
//   c  the derivative graph made from a graph follows the source
//   d  reduced chi^2 / RSS / DOF are recalculated (NLFit, MultiPeak, translated labels);
//      a row the user inserted above R^2 keeps its value (R2C-03); the parameter rows are
//      matched by label too: a row inserted above them / a deleted parameter row (R3C-01);
//      parameter rows relabelled by the user still follow, a fully relabelled sheet is
//      flagged as stale (R4C-01)
//   e  a range left at its default is automatic: appended rows / longer X are used;
//      a range picked with the data selectors is kept (R2C-02)
//   f  appendProject binds worksheet links to the renamed tables, also when the renames
//      chain (T -> T1, T1 -> T11, R2C-01)
//   g  smoothing on a graph keeps its X range on recalculation
//   h  renaming a column keeps the worksheet link on the same column
//   i  NLFit opened without a graph or worksheet has no input table
// =============================================================================

namespace {

struct AppWinGuard169
{
    ApplicationWindow *app = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppWinGuard169(ApplicationWindow *w)
        : app(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (app) {
            app->setHeadlessMode(true);
            app->switchToEnglish();
            app->confirmCloseTable = false;
            app->confirmCloseMatrix = false;
            app->confirmClosePlot2D = false;
            app->confirmClosePlot3D = false;
            app->confirmCloseFolder = false;
            app->confirmCloseNotes = false;
        }
    }
    ~AppWinGuard169()
    {
        if (app) {
            app->savedProject();
            app->setOleEmbeddedMode(true);
            delete app;
            app = nullptr;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    ApplicationWindow *operator->() const { return app; }
};

void pump169()
{
    for (int i = 0; i < 3; ++i)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

Table *linearTable169(ApplicationWindow *w, const QString &name, int rows, double slope,
                      double intercept)
{
    Table *t = w->newTable(name, rows, 2);
    for (int r = 0; r < rows; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, slope * r + intercept);
    }
    return t;
}

Graph *plotFirstY169(ApplicationWindow *w, Table *t)
{
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
    return ml ? ml->activeGraph() : nullptr;
}

//! Least-squares slope/intercept of (x, y), the reference for the fit sheets.
void ols169(const std::vector<double> &x, const std::vector<double> &y, double *slope,
            double *intercept)
{
    const double n = double(x.size());
    double mx = 0.0, my = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        mx += x[i];
        my += y[i];
    }
    mx /= n;
    my /= n;
    double sxy = 0.0, sxx = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        sxy += (x[i] - mx) * (y[i] - my);
        sxx += (x[i] - mx) * (x[i] - mx);
    }
    *slope = sxy / sxx;
    *intercept = my - *slope * mx;
}

bool near169(double a, double b, double tol = 1e-6)
{
    return std::isfinite(a) && std::isfinite(b)
            && std::abs(a - b) <= tol * std::max(1.0, std::max(std::abs(a), std::abs(b)));
}

int countMultiLayers169(ApplicationWindow *w)
{
    int n = 0;
    for (MyWidget *mw : w->windowsList()) {
        if (qobject_cast<MultiLayer *>(mw))
            ++n;
    }
    return n;
}

} // namespace

int runSuite169RecalcLinkIntegrity(ApplicationWindow * /*mw*/)
{
    int fails = 0;
#define CHECK169(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[Suite 169 FAIL] " << msg << " (line " << __LINE__ << ")\n";           \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

    // -------------------------------------------------------------------------
    // 169a (N1-01): the badge menu acts on its own graph; the global switch is layered over
    //               the links' own modes instead of overwriting them.
    // -------------------------------------------------------------------------
    {
        AppWinGuard169 w(new ApplicationWindow());
        RecalcManager *mgr = RecalcManager::instance(w.app);
        Table *t1 = linearTable169(w.app, QStringLiteral("N1a1"), 10, 2.0, 1.0);
        Table *t2 = linearTable169(w.app, QStringLiteral("N1a2"), 10, 3.0, 0.0);
        Table *t3 = linearTable169(w.app, QStringLiteral("N1a3"), 10, 4.0, 0.0);
        Graph *g1 = plotFirstY169(w.app, t1);
        Graph *g2 = plotFirstY169(w.app, t2);
        CHECK169(g1 && g2, "169a: graphs");
        if (g1 && g2) {
            const int id1 = mgr->registerLink(w.app, g1, t1, g1->analysableCurvesList().first(),
                                              QStringLiteral("N1aFit1"), RecalcManager::OpLinearFit);
            const int id2 = mgr->registerLink(w.app, g2, t2, g2->analysableCurvesList().first(),
                                              QStringLiteral("N1aFit2"), RecalcManager::OpLinearFit);
            {
                LinearFitXDialog dlg(w.app, nullptr, t3);
                dlg.accept();
            }
            const QVector<int> wsIds = mgr->linkIds(nullptr);
            CHECK169(id1 > 0 && id2 > 0 && wsIds.size() == 1, "169a: links registered");
            const int id3 = wsIds.isEmpty() ? -1 : wsIds.first();

            mgr->setGraphRecalcMode(g1, RecalcManager::Disabled);
            pump169();
            CHECK169(mgr->linkRecalcMode(id1) == RecalcManager::Disabled,
                     "169a: badge 'Disable' must switch off the link of its graph");
            CHECK169(mgr->linkRecalcMode(id2) == RecalcManager::Auto,
                     "169a: badge 'Disable' on graph 1 changed the link of graph 2");
            CHECK169(mgr->linkRecalcMode(id3) == RecalcManager::Auto,
                     "169a: badge 'Disable' on graph 1 changed the worksheet link");
            CHECK169(g1->property("recalcLockBadgeText").toString() == QLatin1String("[Recalc Off]"),
                     "169a: a switched-off graph must keep its badge (got '"
                             << g1->property("recalcLockBadgeText").toString().toStdString()
                             << "')");
            CHECK169(g2->property("recalcLockState").toString() == QLatin1String("Auto"),
                     "169a: graph 2 badge must stay Auto");

            // Back to Auto from the badge.
            mgr->setGraphRecalcMode(g1, RecalcManager::Auto);
            CHECK169(mgr->linkRecalcMode(id1) == RecalcManager::Auto
                             && g1->property("recalcLockState").toString() == QLatin1String("Auto"),
                     "169a: badge 'Auto' must restore graph 1");

            // A link set to Manual keeps that mode through the global switch.
            mgr->setGraphRecalcMode(g1, RecalcManager::Manual);
            mgr->setRecalcMode(RecalcManager::Disabled);
            CHECK169(mgr->effectiveLinkRecalcMode(id2) == RecalcManager::Disabled,
                     "169a: global Disabled must hold every link back");
            mgr->setRecalcMode(RecalcManager::Auto);
            CHECK169(mgr->linkRecalcMode(id1) == RecalcManager::Manual,
                     "169a: the global switch overwrote the Manual mode of a link");
            CHECK169(mgr->linkRecalcMode(id2) == RecalcManager::Auto
                             && g2->property("recalcLockState").toString() == QLatin1String("Auto"),
                     "169a: global Disabled -> Auto must bring graph 2 back to Auto");

            // Global Manual holds back the Auto links; Auto again recalculates them.
            mgr->setRecalcMode(RecalcManager::Manual);
            t2->setCell(9, 1, 100.0);
            pump169();
            CHECK169(mgr->hasDirtyLinks(g2), "169a: global Manual must leave graph 2 pending");
            mgr->setRecalcMode(RecalcManager::Auto);
            pump169();
            CHECK169(!mgr->hasDirtyLinks(g2), "169a: global Auto must recalculate pending links");
            CHECK169(mgr->linkRecalcMode(id1) == RecalcManager::Manual,
                     "169a: link 1 must still be Manual");
        }
    }

    // -------------------------------------------------------------------------
    // 169b (N1-02): two integrations of the same curve over different ranges keep two links;
    //               both result sheets follow the source.
    // -------------------------------------------------------------------------
    {
        AppWinGuard169 w(new ApplicationWindow());
        RecalcManager *mgr = RecalcManager::instance(w.app);
        Table *t = linearTable169(w.app, QStringLiteral("N1b"), 12, 2.0, 1.0); // y = 2x + 1
        Graph *g = plotFirstY169(w.app, t);
        CHECK169(g, "169b: graph");
        if (g) {
            auto runIntegration = [&](const QString &from, const QString &to) {
                IntegrationXDialog dlg(w.app, g, nullptr, w.app);
                auto *fe = dlg.findChild<QLineEdit *>(QStringLiteral("xfFromEdit_Integrate"));
                auto *te = dlg.findChild<QLineEdit *>(QStringLiteral("xfToEdit_Integrate"));
                if (fe && te) {
                    fe->setText(from);
                    te->setText(to);
                }
                dlg.accept();
            };
            runIntegration(QStringLiteral("0"), QStringLiteral("5"));
            runIntegration(QStringLiteral("3"), QStringLiteral("9"));
            const QVector<int> ids = mgr->linkIds(g);
            CHECK169(ids.size() == 2, "169b: expected 2 integration links, got " << ids.size());
            if (ids.size() == 2) {
                Table *s1 = mgr->linkResultTable(ids[0]);
                Table *s2 = mgr->linkResultTable(ids[1]);
                CHECK169(s1 && s2 && s1 != s2, "169b: each link must keep its own sheet");
                if (s1 && s2) {
                    // integral of 2x + 1 = x^2 + x
                    CHECK169(near169(s1->cell(0, 1), 30.0) && near169(s2->cell(0, 1), 78.0),
                             "169b: initial areas " << s1->cell(0, 1) << ", " << s2->cell(0, 1));
                    for (int r = 0; r < 12; ++r)
                        t->setCell(r, 1, 3.0 * r); // y = 3x: integral 1.5 x^2
                    pump169();
                    CHECK169(near169(s1->cell(0, 1), 37.5),
                             "169b: first integration sheet not recalculated (area "
                                     << s1->cell(0, 1) << ", expected 37.5)");
                    CHECK169(near169(s2->cell(0, 1), 108.0),
                             "169b: second integration sheet area " << s2->cell(0, 1)
                                                                    << ", expected 108");
                    CHECK169(!s1->windowLabel().contains(QLatin1String("Stale")),
                             "169b: first sheet must not be stale");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 169c (N1-03): the derivative graph drawn from a graph is recalculated.
    // -------------------------------------------------------------------------
    {
        AppWinGuard169 w(new ApplicationWindow());
        Table *t = linearTable169(w.app, QStringLiteral("N1c"), 10, 2.0, 1.0);
        Graph *g = plotFirstY169(w.app, t);
        CHECK169(g, "169c: graph");
        if (g) {
            QSet<MultiLayer *> before;
            for (MyWidget *mw : w->windowsList()) {
                if (auto *ml = qobject_cast<MultiLayer *>(mw))
                    before.insert(ml);
            }
            {
                DifferentiationXDialog dlg(w.app, g, nullptr, w.app);
                dlg.accept();
            }
            pump169();
            Graph *dg = nullptr;
            for (MyWidget *mw : w->windowsList()) {
                auto *ml = qobject_cast<MultiLayer *>(mw);
                if (ml && !before.contains(ml))
                    dg = ml->activeGraph();
            }
            CHECK169(dg && dg->curves() == 1, "169c: derivative graph expected");
            auto *dc = dg ? dynamic_cast<DataCurve *>(dg->curve(0)) : nullptr;
            Table *dt = dc ? dc->table() : nullptr;
            CHECK169(dt && near169(dt->cell(4, 1), 2.0), "169c: initial derivative 2");
            for (int r = 0; r < 10; ++r)
                t->setCell(r, 1, 5.0 * r - 1.0);
            pump169();
            if (dt && dc) {
                bool allFive = dt->numRows() == 10;
                for (int r = 0; r < dt->numRows(); ++r)
                    allFive = allFive && near169(dt->cell(r, 1), 5.0);
                CHECK169(allFive, "169c: derivative table not recalculated (row 4 = "
                                          << dt->cell(4, 1) << ", expected 5)");
                CHECK169(dc->dataSize() == 10 && near169(dc->y(4), 5.0),
                         "169c: derivative curve not redrawn (y = "
                                 << (dc->dataSize() > 4 ? dc->y(4) : -1.0) << ")");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 169d (N1-04): reduced chi^2, RSS and DOF of the result sheet follow the recalculation.
    // -------------------------------------------------------------------------
    {
        AppWinGuard169 w(new ApplicationWindow());
        RecalcManager *mgr = RecalcManager::instance(w.app);
        const int n = 41;
        Table *t = w->newTable(QStringLiteral("N1d"), n, 2);
        for (int r = 0; r < n; ++r) {
            const double x = 0.25 * r;
            t->setCell(r, 0, x);
            t->setCell(r, 1, 1.0 + 5.0 * std::exp(-(x - 5.0) * (x - 5.0) / (2.0 * 1.2 * 1.2))
                                     + 0.05 * std::sin(3.0 * x));
        }
        Graph *g = plotFirstY169(w.app, t);
        CHECK169(g, "169d: graph");
        if (g) {
            const QString src = g->analysableCurvesList().first();
            // Stale sentinels 999 in the sheet: the recalculation must replace all of them.
            const QStringList nlNames = NonLinearFit::builtInModelParameters(QStringLiteral("GaussAmp"));
            Table *nlSheet = RecalcManager::writeFitResultSheet(
                    w.app, t, QStringLiteral("FitNL"), QStringLiteral("NL"), nlNames,
                    std::vector<double>(4, 0.0), std::vector<double>(4, 0.0), 0.0, 999.0, 999, 999.0);
            QVariantMap nlp;
            nlp.insert(QStringLiteral("model"), QStringLiteral("GaussAmp"));
            const int nlId = mgr->registerLink(w.app, g, t, src, QStringLiteral("N1dNL"),
                                               RecalcManager::OpNonLinearBuiltIn, nlp, nlSheet);
            t->setCell(20, 1, t->cell(20, 1) + 0.1);
            pump169();
            CHECK169(nlId > 0 && nlSheet, "169d: NLFit link");
            if (nlSheet) {
                const double y0 = nlSheet->cell(0, 1), A = nlSheet->cell(1, 1),
                             xc = nlSheet->cell(2, 1), wd = nlSheet->cell(3, 1);
                double rss = 0.0;
                for (int r = 0; r < n; ++r) {
                    const double x = t->cell(r, 0);
                    const double f = y0 + A * std::exp(-(x - xc) * (x - xc) / (2.0 * wd * wd));
                    rss += (t->cell(r, 1) - f) * (t->cell(r, 1) - f);
                }
                CHECK169(near169(nlSheet->cell(4 + 1, 1), rss / (n - 4), 1e-5),
                         "169d: NLFit reduced chi^2 " << nlSheet->cell(5, 1) << ", by hand "
                                                       << rss / (n - 4));
                CHECK169(near169(nlSheet->cell(4 + 2, 1), rss, 1e-5),
                         "169d: NLFit RSS " << nlSheet->cell(6, 1) << ", by hand " << rss);
                CHECK169(near169(nlSheet->cell(4 + 3, 1), double(n - 4)),
                         "169d: NLFit DOF " << nlSheet->cell(7, 1) << ", expected " << n - 4);
            }

            // MultiPeak (1 Gauss): the three rows must be consistent with the new fit.
            const QStringList mpNames = MultiPeakFit::generateParameterList(1);
            const int mpP = mpNames.size();
            Table *mpSheet = RecalcManager::writeFitResultSheet(
                    w.app, t, QStringLiteral("FitMP"), QStringLiteral("MP"), mpNames,
                    std::vector<double>(size_t(mpP), 0.0), std::vector<double>(size_t(mpP), 0.0),
                    0.0, 999.0, 999, 999.0);
            QVariantMap mpp;
            mpp.insert(QStringLiteral("profile"), int(MultiPeakFit::Gauss));
            mpp.insert(QStringLiteral("peaks"), 1);
            mgr->registerLink(w.app, g, t, src, QStringLiteral("N1dMP"), RecalcManager::OpMultiPeakFit,
                              mpp, mpSheet);
            t->setCell(21, 1, t->cell(21, 1) + 0.1);
            pump169();
            if (mpSheet) {
                const double rChi = mpSheet->cell(mpP + 1, 1);
                const double rss = mpSheet->cell(mpP + 2, 1);
                const double dof = mpSheet->cell(mpP + 3, 1);
                CHECK169(rChi != 999.0 && rss != 999.0 && dof != 999.0,
                         "169d: MultiPeak chi^2/RSS/DOF kept their stale values");
                CHECK169(near169(dof, double(n - mpP)) && near169(rChi * dof, rss, 1e-5),
                         "169d: MultiPeak chi^2 " << rChi << " x DOF " << dof << " != RSS " << rss);
            }
        }

        // Linear fit sheet with translated row labels (Japanese GUI): found by layout, not text.
        Table *lt = linearTable169(w.app, QStringLiteral("N1dLin"), 8, 2.0, 1.0);
        {
            LinearFitXDialog dlg(w.app, nullptr, lt);
            dlg.accept();
        }
        const QVector<int> wsIds = mgr->linkIds(nullptr);
        Table *ls = wsIds.isEmpty() ? nullptr : mgr->linkResultTable(wsIds.last());
        CHECK169(ls && ls->numRows() == 6, "169d: linear fit sheet");
        if (ls) {
            ls->column(0)->setTextAt(2, QString::fromUtf8("決定係数 R^2 (COD)"));
            ls->column(0)->setTextAt(3, QString::fromUtf8("換算カイ二乗 (Reduced χ^2)"));
            ls->column(0)->setTextAt(4, QString::fromUtf8("残差平方和 (RSS)"));
            ls->column(0)->setTextAt(5, QString::fromUtf8("自由度"));
            const double ys[8] = { 1.0, 3.5, 4.5, 7.5, 8.5, 11.5, 12.5, 15.0 };
            std::vector<double> xv, yv;
            for (int r = 0; r < 8; ++r) {
                lt->setCell(r, 1, ys[r]);
                xv.push_back(double(r));
                yv.push_back(ys[r]);
            }
            pump169();
            double b = 0.0, a = 0.0;
            ols169(xv, yv, &b, &a);
            double rss = 0.0;
            for (int r = 0; r < 8; ++r)
                rss += (yv[size_t(r)] - (a + b * xv[size_t(r)])) * (yv[size_t(r)] - (a + b * xv[size_t(r)]));
            CHECK169(near169(ls->cell(1, 1), b), "169d: linear slope " << ls->cell(1, 1) << " vs " << b);
            CHECK169(near169(ls->cell(3, 1), rss / 6.0, 1e-5),
                     "169d: translated 'Reduced chi^2' row " << ls->cell(3, 1) << ", by hand "
                                                             << rss / 6.0);
            CHECK169(near169(ls->cell(4, 1), rss, 1e-5),
                     "169d: translated 'RSS' row " << ls->cell(4, 1) << ", by hand " << rss);
            CHECK169(near169(ls->cell(5, 1), 6.0), "169d: translated DOF row " << ls->cell(5, 1));
        }

        // R2C-03: a row inserted by the user between the parameters and R^2 keeps its value,
        // and every statistic still lands in its own row.
        Table *li = linearTable169(w.app, QStringLiteral("N1dIns"), 8, 2.0, 1.0);
        {
            LinearFitXDialog dlg(w.app, nullptr, li);
            dlg.accept();
        }
        const QVector<int> insIds = mgr->linkIds(nullptr);
        Table *is = insIds.isEmpty() ? nullptr : mgr->linkResultTable(insIds.last());
        CHECK169(is && is != ls && is->numRows() == 6 && is->d_future_table,
                 "169d: second linear fit sheet");
        if (is && is != ls && is->numRows() == 6 && is->d_future_table) {
            is->d_future_table->insertRows(2, 1);
            is->column(1)->setValueAt(2, 12345.0);
            CHECK169(is->numRows() == 7 && is->column(0)->textAt(3).contains(QStringLiteral("R^2")),
                     "169d: row inserted above R^2");
            const double ys[8] = { 1.0, 2.5, 5.5, 7.0, 9.5, 10.5, 13.5, 15.0 };
            std::vector<double> xv, yv;
            for (int r = 0; r < 8; ++r) {
                li->setCell(r, 1, ys[r]);
                xv.push_back(double(r));
                yv.push_back(ys[r]);
            }
            pump169();
            double b = 0.0, a = 0.0;
            ols169(xv, yv, &b, &a);
            double rss = 0.0, sst = 0.0, my = 0.0;
            for (double y : yv)
                my += y / 8.0;
            for (int r = 0; r < 8; ++r) {
                const double e = yv[size_t(r)] - (a + b * xv[size_t(r)]);
                rss += e * e;
                sst += (yv[size_t(r)] - my) * (yv[size_t(r)] - my);
            }
            CHECK169(near169(is->cell(1, 1), b), "169d: slope after the insert " << is->cell(1, 1)
                                                                                << " vs " << b);
            CHECK169(is->cell(2, 1) == 12345.0,
                     "169d: the inserted row was overwritten (" << is->cell(2, 1) << ")");
            CHECK169(near169(is->cell(3, 1), 1.0 - rss / sst, 1e-6),
                     "169d: R^2 row " << is->cell(3, 1) << ", by hand " << 1.0 - rss / sst);
            CHECK169(near169(is->cell(4, 1), rss / 6.0, 1e-5),
                     "169d: reduced chi^2 row " << is->cell(4, 1) << ", by hand " << rss / 6.0);
            CHECK169(near169(is->cell(5, 1), rss, 1e-5),
                     "169d: RSS row " << is->cell(5, 1) << ", by hand " << rss);
            CHECK169(near169(is->cell(6, 1), 6.0), "169d: DOF row " << is->cell(6, 1));
        }

        // R3C-01: the parameter rows are matched by their labels too. Linear fit sheet:
        // B (intercept), A (slope), R^2, reduced chi^2, RSS, DOF.
        auto newLinearSheet = [&](const QString &name, Table **srcOut) -> Table * {
            Table *src = linearTable169(w.app, name, 8, 2.0, 1.0);
            *srcOut = src;
            {
                LinearFitXDialog dlg(w.app, nullptr, src);
                dlg.accept();
            }
            const QVector<int> ids = mgr->linkIds(nullptr);
            Table *sh = ids.isEmpty() ? nullptr : mgr->linkResultTable(ids.last());
            return (sh && sh->numRows() == 6 && sh->d_future_table
                    && sh->column(0)->textAt(0) == QStringLiteral("B")
                    && sh->column(0)->textAt(1) == QStringLiteral("A"))
                    ? sh
                    : nullptr;
        };
        const double ysR3[8] = { 1.0, 3.0, 4.5, 7.5, 9.0, 11.0, 12.5, 15.5 };
        double bR3 = 0.0, aR3 = 0.0, rssR3 = 0.0, sstR3 = 0.0;
        {
            std::vector<double> xv, yv;
            for (int r = 0; r < 8; ++r) {
                xv.push_back(double(r));
                yv.push_back(ysR3[r]);
            }
            ols169(xv, yv, &bR3, &aR3);
            double my = 0.0;
            for (double y : yv)
                my += y / 8.0;
            for (int r = 0; r < 8; ++r) {
                const double e = yv[size_t(r)] - (aR3 + bR3 * xv[size_t(r)]);
                rssR3 += e * e;
                sstR3 += (yv[size_t(r)] - my) * (yv[size_t(r)] - my);
            }
        }
        auto feedR3 = [&](Table *src) {
            for (int r = 0; r < 8; ++r)
                src->setCell(r, 1, ysR3[r]);
            pump169();
        };

        // A row the user inserted above the parameters keeps its label and value.
        Table *topSrc = nullptr;
        Table *top = newLinearSheet(QStringLiteral("N1dTop"), &topSrc);
        CHECK169(top && topSrc, "169d (R3C-01): linear fit sheet for the top insert");
        if (top && topSrc) {
            top->d_future_table->insertRows(0, 1);
            top->column(0)->setTextAt(0, QStringLiteral("my note"));
            top->column(1)->setValueAt(0, 999.0);
            feedR3(topSrc);
            CHECK169(top->column(0)->textAt(0) == QStringLiteral("my note")
                             && top->cell(0, 1) == 999.0,
                     "169d (R3C-01): the inserted row was overwritten ('"
                             << top->column(0)->textAt(0).toStdString() << "' = " << top->cell(0, 1)
                             << ")");
            CHECK169(top->column(0)->textAt(1) == QStringLiteral("B") && near169(top->cell(1, 1), aR3),
                     "169d (R3C-01): B row after the top insert '"
                             << top->column(0)->textAt(1).toStdString() << "' = " << top->cell(1, 1)
                             << ", by hand " << aR3);
            CHECK169(top->column(0)->textAt(2) == QStringLiteral("A") && near169(top->cell(2, 1), bR3),
                     "169d (R3C-01): A row after the top insert '"
                             << top->column(0)->textAt(2).toStdString() << "' = " << top->cell(2, 1)
                             << ", by hand " << bR3);
            CHECK169(top->column(0)->textAt(3).contains(QStringLiteral("R^2"))
                             && near169(top->cell(3, 1), 1.0 - rssR3 / sstR3),
                     "169d (R3C-01): R^2 row after the top insert " << top->cell(3, 1));
            CHECK169(near169(top->cell(5, 1), rssR3, 1e-5) && near169(top->cell(6, 1), 6.0),
                     "169d (R3C-01): RSS/DOF rows after the top insert " << top->cell(5, 1) << ", "
                                                                         << top->cell(6, 1));
        }

        // A deleted parameter row: the other parameter goes to its own row, R^2 keeps its label.
        Table *delSrc = nullptr;
        Table *del = newLinearSheet(QStringLiteral("N1dDel"), &delSrc);
        CHECK169(del && delSrc, "169d (R3C-01): linear fit sheet for the delete");
        if (del && delSrc) {
            del->d_future_table->removeRows(0, 1); // B
            CHECK169(del->numRows() == 5 && del->column(0)->textAt(0) == QStringLiteral("A"),
                     "169d (R3C-01): B row removed");
            feedR3(delSrc);
            CHECK169(del->column(0)->textAt(0) == QStringLiteral("A") && near169(del->cell(0, 1), bR3),
                     "169d (R3C-01): A row after the delete '"
                             << del->column(0)->textAt(0).toStdString() << "' = " << del->cell(0, 1)
                             << ", by hand " << bR3);
            CHECK169(del->column(0)->textAt(1).contains(QStringLiteral("R^2")),
                     "169d (R3C-01): the R^2 row was relabelled '"
                             << del->column(0)->textAt(1).toStdString() << "'");
            CHECK169(near169(del->cell(1, 1), 1.0 - rssR3 / sstR3),
                     "169d (R3C-01): R^2 row after the delete " << del->cell(1, 1) << ", by hand "
                                                               << 1.0 - rssR3 / sstR3);
            CHECK169(near169(del->cell(2, 1), rssR3 / 6.0, 1e-5)
                             && near169(del->cell(3, 1), rssR3, 1e-5)
                             && near169(del->cell(4, 1), 6.0),
                     "169d (R3C-01): chi^2/RSS/DOF rows after the delete " << del->cell(2, 1) << ", "
                             << del->cell(3, 1) << ", " << del->cell(4, 1));
            for (int r = 0; r < del->numRows(); ++r)
                CHECK169(del->column(0)->textAt(r) != QStringLiteral("B"),
                         "169d (R3C-01): the deleted B row came back at row " << r);
            // The user removed the row on purpose: the sheet is not flagged as stale.
            CHECK169(!del->property("torigraph_recalc_stale").toBool()
                             && !del->windowLabel().contains(QStringLiteral("[Stale")),
                     "169d (R4C-01): the sheet with a deleted row was marked stale '"
                             << del->windowLabel().toStdString() << "'");
        }

        // R4C-01: parameter rows relabelled by the user (A -> 傾き, B -> 切片) on an otherwise
        // untouched sheet are still written by position, and the user's labels stay.
        Table *renSrc = nullptr;
        Table *ren = newLinearSheet(QStringLiteral("N1dRen"), &renSrc);
        CHECK169(ren && renSrc, "169d (R4C-01): linear fit sheet for the relabel");
        if (ren && renSrc) {
            const QString slopeJa = QString::fromUtf8("傾き");
            const QString icptJa = QString::fromUtf8("切片");
            ren->column(0)->setTextAt(0, icptJa);
            ren->column(0)->setTextAt(1, slopeJa);
            feedR3(renSrc);
            CHECK169(ren->numRows() == 6, "169d (R4C-01): rows after the relabel " << ren->numRows());
            CHECK169(ren->column(0)->textAt(0) == icptJa && near169(ren->cell(0, 1), aR3),
                     "169d (R4C-01): intercept row '" << ren->column(0)->textAt(0).toStdString()
                                                      << "' = " << ren->cell(0, 1) << ", by hand "
                                                      << aR3);
            CHECK169(ren->column(0)->textAt(1) == slopeJa && near169(ren->cell(1, 1), bR3),
                     "169d (R4C-01): slope row '" << ren->column(0)->textAt(1).toStdString()
                                                  << "' = " << ren->cell(1, 1) << ", by hand " << bR3);
            CHECK169(near169(ren->cell(2, 1), 1.0 - rssR3 / sstR3)
                             && near169(ren->cell(3, 1), rssR3 / 6.0, 1e-5)
                             && near169(ren->cell(4, 1), rssR3, 1e-5)
                             && near169(ren->cell(5, 1), 6.0),
                     "169d (R4C-01): statistics after the relabel " << ren->cell(2, 1) << ", "
                             << ren->cell(3, 1) << ", " << ren->cell(4, 1) << ", " << ren->cell(5, 1));
            for (int r = 0; r < ren->numRows(); ++r) {
                const QString lbl = ren->column(0)->textAt(r);
                CHECK169(lbl != QStringLiteral("A") && lbl != QStringLiteral("B"),
                         "169d (R4C-01): the label of row " << r << " was reset to '"
                                                            << lbl.toStdString() << "'");
            }
            CHECK169(!ren->property("torigraph_recalc_stale").toBool(),
                     "169d (R4C-01): the relabelled sheet was marked stale");
        }

        // R4C-01: when the statistic rows were relabelled as well, the layout cannot be told
        // apart from rows moved by an insert/delete. Nothing is written by position into the
        // relabelled rows, and the sheet is flagged as stale instead of keeping old values
        // silently.
        Table *allSrc = nullptr;
        Table *all = newLinearSheet(QStringLiteral("N1dAll"), &allSrc);
        CHECK169(all && allSrc, "169d (R4C-01): linear fit sheet for the full relabel");
        if (all && allSrc) {
            const QStringList mine = { QStringLiteral("c0"), QStringLiteral("c1"),
                                       QStringLiteral("c2"), QStringLiteral("c3"),
                                       QStringLiteral("c4"), QStringLiteral("c5") };
            std::vector<double> before;
            for (int r = 0; r < 6; ++r) {
                all->column(0)->setTextAt(r, mine[r]);
                before.push_back(all->cell(r, 1));
            }
            feedR3(allSrc);
            bool kept = all->numRows() == 6;
            for (int r = 0; kept && r < 6; ++r)
                kept = all->column(0)->textAt(r) == mine[r] && all->cell(r, 1) == before[size_t(r)];
            CHECK169(kept, "169d (R4C-01): a fully relabelled sheet was rewritten by position");
            CHECK169(all->property("torigraph_recalc_stale").toBool()
                             && all->windowLabel().contains(QStringLiteral("[Stale")),
                     "169d (R4C-01): the fully relabelled sheet is not flagged as stale '"
                             << all->windowLabel().toStdString() << "'");
        }
    }

    // -------------------------------------------------------------------------
    // 169e (N1-05): a range left at its default is stored as automatic.
    // -------------------------------------------------------------------------
    {
        AppWinGuard169 w(new ApplicationWindow());
        RecalcManager *mgr = RecalcManager::instance(w.app);
        // Worksheet input: rows appended after the dialog are part of the next recalculation.
        Table *t = linearTable169(w.app, QStringLiteral("N1e"), 10, 2.0, 1.0);
        {
            LinearFitXDialog dlg(w.app, nullptr, t);
            dlg.accept();
        }
        const QVector<int> wsIds = mgr->linkIds(nullptr);
        CHECK169(wsIds.size() == 1, "169e: worksheet link");
        if (wsIds.size() == 1) {
            const QVariantMap p = mgr->linkParams(wsIds.first());
            CHECK169(!p.contains(QStringLiteral("xFrom")) && p.value(QStringLiteral("autoRange")).toBool()
                             && p.value(QStringLiteral("endRow")).toInt() == -1,
                     "169e: default range must be stored as automatic");
            Table *sheet = mgr->linkResultTable(wsIds.first());
            t->setNumRows(14);
            std::vector<double> xv, yv;
            for (int r = 0; r < 14; ++r) {
                const double y = r < 10 ? 2.0 * r + 1.0 : 100.0;
                if (r >= 10) {
                    t->setCell(r, 0, double(r));
                    t->setCell(r, 1, y);
                }
                xv.push_back(double(r));
                yv.push_back(y);
            }
            pump169();
            double b = 0.0, a = 0.0;
            ols169(xv, yv, &b, &a);
            CHECK169(sheet && near169(sheet->cell(1, 1), b),
                     "169e: appended rows not fitted (slope " << (sheet ? sheet->cell(1, 1) : 0.0)
                                                              << ", expected " << b << ")");
        }

        // Graph input: a point moved beyond the old X maximum is fitted.
        Table *tg = linearTable169(w.app, QStringLiteral("N1eG"), 10, 2.0, 1.0);
        Graph *g = plotFirstY169(w.app, tg);
        CHECK169(g, "169e: graph");
        if (g) {
            {
                LinearFitXDialog dlg(w.app, g, nullptr);
                dlg.accept();
            }
            const QVector<int> gIds = mgr->linkIds(g);
            CHECK169(gIds.size() == 1 && !mgr->linkParams(gIds.value(0)).contains(QStringLiteral("xTo")),
                     "169e: graph link must not freeze the X range");
            Table *sheet = gIds.isEmpty() ? nullptr : mgr->linkResultTable(gIds.first());
            tg->setCell(9, 0, 20.0);
            tg->setCell(9, 1, 100.0);
            pump169();
            std::vector<double> xv, yv;
            for (int r = 0; r < 10; ++r) {
                xv.push_back(tg->cell(r, 0));
                yv.push_back(tg->cell(r, 1));
            }
            double b = 0.0, a = 0.0;
            ols169(xv, yv, &b, &a);
            CHECK169(sheet && near169(sheet->cell(1, 1), b),
                     "169e: point beyond the old Xmax dropped (slope "
                             << (sheet ? sheet->cell(1, 1) : 0.0) << ", expected " << b << ")");
        }

        // R2C-02: a range picked with the data selectors (left open) is stored with the link,
        // so the recalculation keeps fitting the selected points only.
        Table *tsel = w->newTable(QStringLiteral("N1eSel"), 10, 2);
        for (int r = 0; r < 10; ++r) {
            tsel->setCell(r, 0, double(r));
            tsel->setCell(r, 1, r < 5 ? 2.0 * r + 1.0 : 14.0 * r - 50.0);
        }
        Graph *gsel = plotFirstY169(w.app, tsel);
        CHECK169(gsel && gsel->curves() == 1, "169e: selector graph");
        if (gsel && gsel->curves() == 1) {
            const bool selOn = gsel->enableRangeSelectors();
            auto *rs = gsel->findChild<RangeSelectorTool *>();
            if (selOn && rs)
                rs->selectCurvePoint(gsel->curve(0), 5);
            CHECK169(selOn && rs && near169(rs->minXValue(), 5.0) && near169(rs->maxXValue(), 9.0),
                     "169e: data selectors on 5..9 (" << (rs ? rs->minXValue() : -1.0) << ".."
                                                       << (rs ? rs->maxXValue() : -1.0) << ")");
            {
                LinearFitXDialog dlg(w.app, gsel, nullptr);
                dlg.accept();
            }
            const QVector<int> sIds = mgr->linkIds(gsel);
            CHECK169(sIds.size() == 1, "169e: selector link");
            if (sIds.size() == 1) {
                const QVariantMap sp = mgr->linkParams(sIds.first());
                CHECK169(sp.contains(QStringLiteral("xFrom")) && sp.contains(QStringLiteral("xTo"))
                                 && near169(sp.value(QStringLiteral("xFrom")).toDouble(), 5.0)
                                 && near169(sp.value(QStringLiteral("xTo")).toDouble(), 9.0)
                                 && !sp.value(QStringLiteral("autoRange")).toBool(),
                         "169e: the selected range must be stored with the link");
                Table *ssheet = mgr->linkResultTable(sIds.first());
                CHECK169(ssheet && near169(ssheet->cell(1, 1), 14.0),
                         "169e: initial slope over the selection "
                                 << (ssheet ? ssheet->cell(1, 1) : 0.0));
                tsel->setCell(1, 1, 40.0);
                pump169();
                CHECK169(gsel->rangeSelectorsEnabled(), "169e: selectors still open");
                CHECK169(ssheet && near169(ssheet->cell(1, 1), 14.0),
                         "169e: recalculation left the selected range (slope "
                                 << (ssheet ? ssheet->cell(1, 1) : 0.0) << ")");
                // Closing the selectors must not widen the fit to the whole curve.
                gsel->disableTools();
                tsel->setCell(2, 1, -30.0);
                pump169();
                CHECK169(!gsel->rangeSelectorsEnabled() && ssheet
                                 && near169(ssheet->cell(1, 1), 14.0),
                         "169e: after closing the selectors the fit left the selected range "
                         "(slope " << (ssheet ? ssheet->cell(1, 1) : 0.0) << ")");
            }
        }

        // Links of older projects keep their stored range.
        Table *to = linearTable169(w.app, QStringLiteral("N1eOld"), 12, 2.0, 1.0);
        Table *oldSheet = RecalcManager::writeFitResultSheet(
                w.app, nullptr, QStringLiteral("FitOld"), QStringLiteral("old"),
                // The labels of a linear fit sheet: B (intercept), then A (slope). The parameter
                // rows are matched by label (R3C-01).
                QStringList() << QStringLiteral("B") << QStringLiteral("A"), { 0.0, 0.0 },
                { 0.0, 0.0 }, 0.0, 0.0, 0, 0.0);
        QVariantMap op;
        op.insert(QStringLiteral("xCol"), to->column(0)->name());
        op.insert(QStringLiteral("yCol"), to->column(1)->name());
        op.insert(QStringLiteral("startRow"), 0);
        op.insert(QStringLiteral("endRow"), 9);
        op.insert(QStringLiteral("xFrom"), 0.0);
        op.insert(QStringLiteral("xTo"), 9.0);
        const int oldId = mgr->registerLink(w.app, nullptr, to, QStringLiteral("old"), QString(),
                                            RecalcManager::OpLinearFit, op, oldSheet);
        to->setCell(10, 1, 500.0);
        to->setCell(11, 1, 900.0);
        pump169();
        CHECK169(oldId > 0 && oldSheet && near169(oldSheet->cell(1, 1), 2.0),
                 "169e: stored range of an old link must still apply (slope "
                         << (oldSheet ? oldSheet->cell(1, 1) : 0.0) << ")");
    }

    // -------------------------------------------------------------------------
    // 169f (N1-06): appendProject binds the worksheet links to the renamed tables.
    // -------------------------------------------------------------------------
    {
        QTemporaryDir tmp;
        const QString prjB = tmp.path() + QStringLiteral("/n1f_b.sciprj");
        {
            AppWinGuard169 b(new ApplicationWindow());
            Table *tb = linearTable169(b.app, QStringLiteral("N1fSrc"), 6, 3.0, 2.0);
            {
                LinearFitXDialog dlg(b.app, nullptr, tb);
                dlg.accept();
            }
            QFile f(prjB);
            CHECK169(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "169f: save B");
            f.write(b->saveProjectToByteArray());
            f.close();
        }
        AppWinGuard169 a(new ApplicationWindow());
        RecalcManager *mgr = RecalcManager::instance(a.app);
        Table *ta = linearTable169(a.app, QStringLiteral("N1fSrc"), 6, 10.0, 0.0);
        {
            LinearFitXDialog dlg(a.app, nullptr, ta);
            dlg.accept();
        }
        const QVector<int> idsA = mgr->linkIds(nullptr);
        Table *sheetA = idsA.isEmpty() ? nullptr : mgr->linkResultTable(idsA.first());
        QSet<Table *> tablesA;
        for (MyWidget *mw : a->windowsList()) {
            if (auto *tbl = qobject_cast<Table *>(mw))
                tablesA.insert(tbl);
        }
        a->appendProject(prjB);
        pump169();
        Table *srcB = nullptr;
        Table *sheetB = nullptr;
        for (MyWidget *mw : a->windowsList()) {
            auto *tbl = qobject_cast<Table *>(mw);
            if (!tbl || tablesA.contains(tbl))
                continue;
            if (tbl->column(0) && tbl->column(0)->columnMode() == SciDAVis::ColumnMode::Text)
                sheetB = tbl;
            else
                srcB = tbl;
        }
        CHECK169(sheetA && srcB && sheetB, "169f: appended tables");
        CHECK169(mgr->linkIds(nullptr).size() == 2, "169f: expected 2 worksheet links, got "
                                                            << mgr->linkIds(nullptr).size());
        if (sheetA && srcB && sheetB) {
            CHECK169(near169(sheetB->cell(1, 1), 3.0), "169f: appended sheet slope "
                                                               << sheetB->cell(1, 1));
            for (int r = 0; r < 6; ++r)
                ta->setCell(r, 1, 20.0 * r);
            pump169();
            CHECK169(near169(sheetA->cell(1, 1), 20.0), "169f: own sheet slope " << sheetA->cell(1, 1));
            CHECK169(near169(sheetB->cell(1, 1), 3.0),
                     "169f: editing this project's table rewrote the appended sheet (slope "
                             << sheetB->cell(1, 1) << ")");
            for (int r = 0; r < 6; ++r)
                srcB->setCell(r, 1, 7.0 * r);
            pump169();
            CHECK169(near169(sheetB->cell(1, 1), 7.0),
                     "169f: appended sheet must follow its own table (slope " << sheetB->cell(1, 1)
                                                                              << ")");
            CHECK169(near169(sheetA->cell(1, 1), 20.0),
                     "169f: appended table rewrote this project's sheet");
        }
    }

    // -------------------------------------------------------------------------
    // 169f (R2C-01): chained renames on appendProject. B holds T and T1, A holds T: B's T
    //                becomes T1 and B's T1 becomes T11; each link must keep its own table.
    // -------------------------------------------------------------------------
    {
        QTemporaryDir tmp;
        const QString prjB = tmp.path() + QStringLiteral("/n1f_chain.sciprj");
        {
            AppWinGuard169 b(new ApplicationWindow());
            Table *t0 = linearTable169(b.app, QStringLiteral("N1fT"), 6, 3.0, 2.0);
            {
                LinearFitXDialog dlg(b.app, nullptr, t0);
                dlg.accept();
            }
            Table *t1 = linearTable169(b.app, QStringLiteral("N1fT1"), 6, 5.0, 1.0);
            {
                LinearFitXDialog dlg(b.app, nullptr, t1);
                dlg.accept();
            }
            QFile f(prjB);
            CHECK169(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "169f: save chained B");
            f.write(b->saveProjectToByteArray());
            f.close();
        }
        AppWinGuard169 a(new ApplicationWindow());
        RecalcManager *mgr = RecalcManager::instance(a.app);
        Table *ta = linearTable169(a.app, QStringLiteral("N1fT"), 6, 10.0, 0.0);
        {
            LinearFitXDialog dlg(a.app, nullptr, ta);
            dlg.accept();
        }
        const QVector<int> idsA = mgr->linkIds(nullptr);
        Table *sheetA = idsA.isEmpty() ? nullptr : mgr->linkResultTable(idsA.first());
        QSet<Table *> tablesA;
        for (MyWidget *mw : a->windowsList()) {
            if (auto *tbl = qobject_cast<Table *>(mw))
                tablesA.insert(tbl);
        }
        a->appendProject(prjB);
        pump169();
        // Tell the appended tables apart by their data, not by the names given on the append.
        Table *srcT = nullptr, *srcT1 = nullptr, *sheetT = nullptr, *sheetT1 = nullptr;
        for (MyWidget *mw : a->windowsList()) {
            auto *tbl = qobject_cast<Table *>(mw);
            if (!tbl || tablesA.contains(tbl))
                continue;
            if (tbl->column(0) && tbl->column(0)->columnMode() == SciDAVis::ColumnMode::Text) {
                if (near169(tbl->cell(1, 1), 3.0))
                    sheetT = tbl;
                else if (near169(tbl->cell(1, 1), 5.0))
                    sheetT1 = tbl;
            } else if (near169(tbl->cell(1, 1), 5.0)) {
                srcT = tbl;
            } else if (near169(tbl->cell(1, 1), 6.0)) {
                srcT1 = tbl;
            }
        }
        CHECK169(sheetA && srcT && srcT1 && sheetT && sheetT1, "169f: chained appended tables");
        if (srcT && srcT1) {
            std::cout << "[INFO] 169f chained renames: N1fT -> " << srcT->name().toStdString()
                      << ", N1fT1 -> " << srcT1->name().toStdString() << "\n";
            CHECK169(srcT->name() == QLatin1String("N1fT1")
                             && srcT1->name() == QLatin1String("N1fT11"),
                     "169f: expected the chained names N1fT1 / N1fT11");
        }
        CHECK169(mgr->linkIds(nullptr).size() == 3, "169f: expected 3 worksheet links, got "
                                                            << mgr->linkIds(nullptr).size());
        if (sheetA && srcT && srcT1 && sheetT && sheetT1) {
            for (int r = 0; r < 6; ++r)
                srcT1->setCell(r, 1, 21.0 * r);
            pump169();
            CHECK169(near169(sheetT1->cell(1, 1), 21.0),
                     "169f: the sheet of B's T1 must follow it (slope " << sheetT1->cell(1, 1) << ")");
            CHECK169(near169(sheetT->cell(1, 1), 3.0),
                     "169f: editing B's T1 rewrote the sheet of B's T (slope " << sheetT->cell(1, 1)
                                                                               << ")");
            CHECK169(near169(sheetA->cell(1, 1), 10.0), "169f: editing B's T1 rewrote A's sheet");
            for (int r = 0; r < 6; ++r)
                srcT->setCell(r, 1, 7.0 * r);
            pump169();
            CHECK169(near169(sheetT->cell(1, 1), 7.0),
                     "169f: the sheet of B's T must follow it (slope " << sheetT->cell(1, 1) << ")");
            CHECK169(near169(sheetT1->cell(1, 1), 21.0),
                     "169f: editing B's T rewrote the sheet of B's T1 (slope " << sheetT1->cell(1, 1)
                                                                               << ")");
            CHECK169(near169(sheetA->cell(1, 1), 10.0), "169f: editing B's T rewrote A's sheet");
        }
    }

    // -------------------------------------------------------------------------
    // 169g (N1-07): graph smoothing over an X range keeps that range when recalculated.
    // -------------------------------------------------------------------------
    {
        AppWinGuard169 w(new ApplicationWindow());
        RecalcManager *mgr = RecalcManager::instance(w.app);
        Table *t = w->newTable(QStringLiteral("N1g"), 20, 2);
        for (int r = 0; r < 20; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, std::sin(0.4 * r) + 0.1 * r);
        }
        Graph *g = plotFirstY169(w.app, t);
        CHECK169(g, "169g: graph");
        if (g) {
            const QString src = g->analysableCurvesList().first();
            {
                SmoothCurveDialog sd(SmoothFilter::Average, w.app);
                sd.setGraph(g);
                auto *fe = sd.findChild<QLineEdit *>(QStringLiteral("xfFromEdit_Smooth"));
                auto *te = sd.findChild<QLineEdit *>(QStringLiteral("xfToEdit_Smooth"));
                if (fe && te) {
                    fe->setText(QStringLiteral("4"));
                    te->setText(QStringLiteral("13"));
                }
                sd.accept();
            }
            auto outCurve = [&]() -> QwtPlotCurve * {
                for (int i = 0; i < g->curves(); ++i) {
                    if (g->curve(i) && g->curve(i)->title().text() != src)
                        return g->curve(i);
                }
                return nullptr;
            };
            QwtPlotCurve *c0 = outCurve();
            CHECK169(c0 && c0->dataSize() == 10, "169g: smoothed points in [4, 13]: "
                                                         << (c0 ? c0->dataSize() : -1));
            const QVector<int> ids = mgr->linkIds(g);
            CHECK169(ids.size() == 1
                             && near169(mgr->linkParams(ids.value(0)).value(QStringLiteral("xFrom")).toDouble(), 4.0)
                             && near169(mgr->linkParams(ids.value(0)).value(QStringLiteral("xTo")).toDouble(), 13.0),
                     "169g: the X range must be stored with the link");
            t->setCell(8, 1, 5.0);
            pump169();
            QwtPlotCurve *c1 = outCurve();
            CHECK169(g->curves() == 2 && c1 && c1->dataSize() == 10 && c1->minXValue() >= 4.0 - 1e-9
                             && c1->maxXValue() <= 13.0 + 1e-9,
                     "169g: recalculation smoothed outside the range (" << (c1 ? c1->dataSize() : -1)
                                                                         << " points)");
        }
    }

    // -------------------------------------------------------------------------
    // 169h (N1-08): renaming an input column keeps the worksheet link on that column.
    // -------------------------------------------------------------------------
    {
        AppWinGuard169 w(new ApplicationWindow());
        RecalcManager *mgr = RecalcManager::instance(w.app);
        Table *t = linearTable169(w.app, QStringLiteral("N1h"), 8, 2.0, 1.0);
        {
            LinearFitXDialog dlg(w.app, nullptr, t);
            dlg.accept();
        }
        const QVector<int> ids = mgr->linkIds(nullptr);
        CHECK169(ids.size() == 1, "169h: worksheet link");
        if (ids.size() == 1) {
            t->setColName(1, QStringLiteral("Strain"));
            pump169();
            CHECK169(mgr->linkParams(ids.first()).value(QStringLiteral("yCol")).toString()
                             == QLatin1String("Strain"),
                     "169h: yCol not renamed (" << mgr->linkParams(ids.first())
                                                         .value(QStringLiteral("yCol"))
                                                         .toString()
                                                         .toStdString()
                                                << ")");
            for (int r = 0; r < 8; ++r)
                t->setCell(r, 1, 4.0 * r + 1.0);
            pump169();
            Table *sheet = mgr->linkResultTable(ids.first());
            CHECK169(sheet && near169(sheet->cell(1, 1), 4.0)
                             && mgr->lastErrorForLink(ids.first()).isEmpty(),
                     "169h: recalculation after the rename failed (slope "
                             << (sheet ? sheet->cell(1, 1) : 0.0) << ", error '"
                             << mgr->lastErrorForLink(ids.first()).toStdString() << "')");
        }
    }

    // -------------------------------------------------------------------------
    // 169i (N1-09): NLFit opened with neither a graph nor a worksheet has no input yet.
    // -------------------------------------------------------------------------
    {
        AppWinGuard169 w(new ApplicationWindow());
        linearTable169(w.app, QStringLiteral("N1iFirst"), 5, 1.0, 0.0);
        linearTable169(w.app, QStringLiteral("N1iSecond"), 5, 1.0, 0.0);
        FitDialog fd(w.app);
        fd.setSourceTable(nullptr);
        auto *box = fd.findChild<QComboBox *>(QStringLiteral("fitInputTableBox"));
        CHECK169(box && box->count() == 3, "169i: placeholder + 2 tables expected");
        CHECK169(box && qobject_cast<Table *>(box->currentData().value<QObject *>()) == nullptr,
                 "169i: input must stay empty (got '"
                         << (box ? box->currentText().toStdString() : std::string()) << "')");
        CHECK169(countMultiLayers169(w.app) == 0, "169i: no graph");
        // Picking a table still works.
        if (box && box->count() == 3) {
            box->setCurrentIndex(2);
            CHECK169(qobject_cast<Table *>(box->currentData().value<QObject *>())
                             == w->table(QStringLiteral("N1iSecond")),
                     "169i: choosing a table");
        }
    }

#undef CHECK169
    if (fails == 0)
        std::cout << "Suite 169 (recalculation link integrity) PASSED" << std::endl;
    return fails == 0 ? 0 : 1;
}

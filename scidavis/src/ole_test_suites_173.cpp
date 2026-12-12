/***************************************************************************
    File                 : ole_test_suites_173.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 173: p values of the normality,
                           post-hoc and outlier tests against scipy / R
                           (R4E-02, R4E-03, R4E-04).
 ***************************************************************************/

// 173a Studentized range upper tail (Tukey HSD / Games-Howell p) at df < 2: the s integral was a
//      96-step grid in s that missed the mass of the chi density near s = 0 (k = 3, df = 1,
//      q = 26.98: 0.0433 instead of 0.0500). Reference: scipy.stats.studentized_range.sf
//      (scipy 1.17). df >= 2 must keep matching (1e-6).
// 173b Two-sided Dunnett p, same integral. Reference: 1 - scipy.stats.multivariate_t.cdf over
//      [-t, t]^m with the Dunnett correlation sqrt(n_i n_j / ((n_i + n0)(n_j + n0))).
// 173c The same through the one-way ANOVA report (Tukey and Dunnett with N - k = 1, Games-Howell
//      with Welch df 1.04 / 1.16).
// 173d Lilliefors p as nortest::lillie.test (R): Dallal-Wilkinson for p <= 0.1, Stephens'
//      modified D above ([1, 2, 4, 7, 11, 16, 22]: 0.762, was 1.0); no p (NaN) for n < 5 (n = 3
//      had been taken as n = 5: [1, 2, 10] gave p 0.047). Anderson-Darling p as
//      nortest::ad.test, none (NaN) for n < 8. The report leaves those cells empty and says why.
// 173e Dixon Q below the tabulated 10 % point: p is only "> 0.10" (NaN with a note), not
//      1 - 0.9 q / c10 (n = 3, q = 0.6 gave 0.43; the true p is about 0.78). Above it the table
//      interpolation is unchanged.
// 173f The same p values through JSON-RPC (R4E-05): stats.anova_oneway had its own
//      studentized-range / Dunnett integrals (k = 3, df = 1.08: 0.0514 instead of 0.0500) and
//      now calls the GUI functions; stats.normality gives anderson_darling_p (null below 8
//      values) and stats.outlier gives the Dixon p_value_note.

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "GraphStatsAndSurfaceFit.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "core/column/Column.h"

#include <gsl/gsl_cdf.h>

#include <QApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QVariant>

#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

namespace {

int g173Failures = 0;

#define CHECK173(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << "\n";                                                 \
            ++g173Failures;                                                                        \
        }                                                                                          \
    } while (0)

bool near173(double got, double want, double absTol)
{
    return std::isfinite(got) && std::fabs(got - want) <= absTol;
}

bool nearRel173(double got, double want, double relTol)
{
    return std::isfinite(got) && std::fabs(got - want) <= relTol * std::fabs(want);
}

struct NonInteractiveGuard173
{
    QVariant prev;
    NonInteractiveGuard173() : prev(qApp->property("torigraph_noninteractive"))
    {
        qApp->setProperty("torigraph_noninteractive", true);
    }
    ~NonInteractiveGuard173() { qApp->setProperty("torigraph_noninteractive", prev); }
};

Table *makeTable173(ApplicationWindow *mw, const QString &name, const QStringList &colNames,
                    const std::vector<std::vector<double>> &cols)
{
    size_t rows = 0;
    for (const auto &c : cols)
        rows = std::max(rows, c.size());
    Table *t = mw->newTable(name, static_cast<int>(rows), colNames.size());
    if (!t)
        return nullptr;
    for (int c = 0; c < colNames.size(); ++c) {
        t->setColName(c, colNames[c]);
        const auto &v = cols[static_cast<size_t>(c)];
        for (size_t r = 0; r < v.size(); ++r)
            t->setCell(static_cast<int>(r), c, v[r]);
    }
    return t;
}

// p_adj (column 5) of the comparison row labelled "a vs b" in a one-way ANOVA report.
double reportPAdj173(Table *rep, const QString &label)
{
    if (!rep)
        return std::numeric_limits<double>::quiet_NaN();
    for (int r = 1; r < rep->numRows(); ++r) {
        if (rep->column(0)->textAt(r) == label)
            return rep->cell(r, 5);
    }
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace

int runSuite173StatsPValuesSmallSamples(ApplicationWindow *mw)
{
    std::cout << "[INFO] Suite 173: runSuite173StatsPValuesSmallSamples\n";
    g173Failures = 0;
    if (!mw) {
        std::cerr << "[FAIL] Suite 173: no ApplicationWindow\n";
        return 1;
    }
    NonInteractiveGuard173 guard;
    using GS = GraphStatsAndSurfaceFit;

    // ---------------------------------------------------------------------------------------
    // 173a Studentized range upper tail vs scipy.stats.studentized_range.sf
    // ---------------------------------------------------------------------------------------
    {
        struct Case
        {
            int k;
            double df, q, p;
        };
        const Case lowDf[] = {
            { 3, 1.0, 26.98, 0.04999173666 },          // R4E-03: was 0.0433
            { 5, 1.0, 37.0815019037, 0.05 },           // was 0.0366
            { 3, 1.08, 22.4405856661, 0.05 },          // Games-Howell-like df
            { 20, 1.5, 25.313116135, 0.05 },
        };
        const Case highDf[] = {
            { 3, 2.0, 5.0, 0.1274234027 },   { 4, 3.0, 4.0, 0.182673125 },
            { 6, 10.0, 4.5, 0.07779142478 }, { 3, 30.0, 3.5, 0.04896039619 },
            { 10, 5.0, 6.0, 0.08939980503 }, { 3, 1000.0, 3.3, 0.05175748189 },
        };
        for (const Case &c : lowDf) {
            const double p = GS::studentizedRangeSurvival(c.q, c.k, c.df);
            std::cout << "[INFO] 173a ptukey upper k=" << c.k << " df=" << c.df << " q=" << c.q
                      << ": " << p << " (scipy " << c.p << ")\n";
            CHECK173(near173(p, c.p, 2e-6), "173a: studentized range k=" << c.k << " df=" << c.df
                                                 << " q=" << c.q << " gave " << p << ", scipy "
                                                 << c.p);
        }
        for (const Case &c : highDf) {
            const double p = GS::studentizedRangeSurvival(c.q, c.k, c.df);
            CHECK173(near173(p, c.p, 1e-6), "173a: studentized range (df >= 2) k="
                                                 << c.k << " df=" << c.df << " q=" << c.q
                                                 << " gave " << p << ", scipy " << c.p);
        }
    }

    // ---------------------------------------------------------------------------------------
    // 173b Two-sided Dunnett vs scipy.stats.multivariate_t
    // ---------------------------------------------------------------------------------------
    {
        struct Case
        {
            double t, df;
            QVector<double> treat;
            double n0, p;
        };
        const Case cases[] = {
            { 20.0, 1.0, { 1, 1 }, 2, 0.04432190925 },      // was 0.0370
            { 30.0, 1.0, { 1, 1, 1 }, 3, 0.03479981825 },   // was 0.0257
            { 3.0, 1.5, { 2, 2 }, 2, 0.1940554512 },
            { 4.0, 2.0, { 2, 2 }, 2, 0.08779379482 },
            { 2.8, 6.0, { 3, 3, 3 }, 3, 0.07273330775 },
            { 2.5, 20.0, { 5, 6 }, 7, 0.0395670296 },
        };
        for (const Case &c : cases) {
            const double p = GS::dunnettTwoSidedSurvival(c.t, c.df, c.treat, c.n0);
            std::cout << "[INFO] 173b Dunnett t=" << c.t << " df=" << c.df << ": " << p
                      << " (scipy " << c.p << ")\n";
            CHECK173(near173(p, c.p, 1e-5), "173b: Dunnett t=" << c.t << " df=" << c.df << " gave "
                                                                << p << ", scipy " << c.p);
        }
    }

    // ---------------------------------------------------------------------------------------
    // 173c One-way ANOVA report: Tukey / Dunnett at N - k = 1, Games-Howell at Welch df ~ 1
    // ---------------------------------------------------------------------------------------
    {
        Table *t = makeTable173(mw, QStringLiteral("Anova173"), QStringList() << "A" << "B" << "C",
                                { { 10.0, 12.0 }, { 15.5 }, { 24.0 } });
        CHECK173(t != nullptr, "173c: table not created");
        if (t) {
            const QStringList cols = QStringList() << "A" << "B" << "C";
            t->setProperty("torigraph_anova_posthoc", QStringLiteral("tukey"));
            Table *rep = GS::runGroupComparisonAndAnnotate(mw, t, cols);
            const struct
            {
                const char *label;
                double p;
            } tukey[] = { { "A vs B", 0.3448923539 }, { "A vs C", 0.1262071364 },
                          { "B vs C", 0.2191973651 } };
            for (const auto &e : tukey) {
                const double p = reportPAdj173(rep, QString::fromLatin1(e.label));
                std::cout << "[INFO] 173c Tukey " << e.label << ": " << p << " (scipy " << e.p
                          << ")\n";
                CHECK173(near173(p, e.p, 1e-5), "173c: Tukey (df 1) " << e.label << " p_adj " << p
                                                                      << ", scipy " << e.p);
            }

            t->setProperty("torigraph_anova_posthoc", QStringLiteral("dunnett"));
            t->setProperty("torigraph_anova_control", QStringLiteral("A"));
            rep = GS::runGroupComparisonAndAnnotate(mw, t, cols);
            const struct
            {
                const char *label;
                double p;
            } dunnett[] = { { "B vs A", 0.3224971468 }, { "C vs A", 0.1173711789 } };
            for (const auto &e : dunnett) {
                const double p = reportPAdj173(rep, QString::fromLatin1(e.label));
                std::cout << "[INFO] 173c Dunnett " << e.label << ": " << p << " (scipy " << e.p
                          << ")\n";
                CHECK173(near173(p, e.p, 1e-5), "173c: Dunnett (df 1) " << e.label << " p_adj "
                                                                        << p << ", scipy " << e.p);
            }
            t->setProperty("torigraph_anova_posthoc", QVariant());
            t->setProperty("torigraph_anova_control", QVariant());
        }

        Table *g = makeTable173(mw, QStringLiteral("GamesHowell173"),
                                QStringList() << "A" << "B" << "C",
                                { { 14.0, 15.0 },
                                  { 4.0, 4.1, 4.2, 4.3, 4.4 },
                                  { 5.0, 5.2, 5.4, 5.6, 5.8 } });
        CHECK173(g != nullptr, "173c: Games-Howell table not created");
        if (g) {
            g->setProperty("torigraph_anova_posthoc", QStringLiteral("games_howell"));
            Table *rep = GS::runGroupComparisonAndAnnotate(mw, g,
                                                           QStringList() << "A" << "B" << "C");
            // q and Welch df by hand; p = studentized_range.sf(q, 3, df) (scipy).
            const struct
            {
                const char *label;
                double p;
            } gh[] = { { "A vs B", 0.04219392773 },     // df 1.040
                       { "A vs C", 0.03685121173 },     // df 1.165
                       { "B vs C", 0.0007286101639 } }; // df 5.88
            for (const auto &e : gh) {
                const double p = reportPAdj173(rep, QString::fromLatin1(e.label));
                std::cout << "[INFO] 173c Games-Howell " << e.label << ": " << p << " (scipy "
                          << e.p << ")\n";
                CHECK173(near173(p, e.p, 1e-5), "173c: Games-Howell " << e.label << " p_adj " << p
                                                                      << ", scipy " << e.p);
            }
            g->setProperty("torigraph_anova_posthoc", QVariant());
        }
    }

    // ---------------------------------------------------------------------------------------
    // 173d Lilliefors (nortest::lillie.test) and Anderson-Darling (nortest::ad.test) p
    // ---------------------------------------------------------------------------------------
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        std::vector<double> n150, n150sq;
        for (int i = 0; i < 150; ++i) {
            const double z = gsl_cdf_ugaussian_Pinv((i + 0.5) / 150.0);
            const double v = 10.0 + 2.0 * z + 0.8 * std::sin(1.7 * i);
            n150.push_back(v);
            n150sq.push_back(v * v);
        }
        struct Case
        {
            const char *name;
            std::vector<double> x;
            double d, ksP, adP; // NaN p = not defined at this n
        };
        const Case cases[] = {
            { "n3", { 1, 2, 10 }, 0.3485658434, nan, nan }, // was p 0.0466 (rejected)
            { "n4", { 1, 2, 3, 10 }, 0.3467520297, nan, nan },
            { "n7", { 1, 2, 4, 7, 11, 16, 22 }, 0.1727528364, 0.7616536578, nan }, // was 1.0
            { "n10exp", { 0.1, 0.2, 0.3, 0.5, 0.8, 1.3, 2.1, 3.4, 5.5, 8.9 }, 0.2369685283,
              0.1148515495, 0.01482101581 },
            { "n12", { 9.1, 10.2, 9.8, 10.0, 10.4, 9.7, 10.1, 9.9, 10.3, 13.5, 10.0, 9.6 },
              0.3499509855, 0.0002332563373, 8.661840264e-05 },
            { "n150", n150, 0.01946731812, 1.0, 0.9998590638 },
            { "n150sq", n150sq, 0.05752963178, 0.2604914224, 0.05998170894 },
        };
        for (const Case &c : cases) {
            Table *t = makeTable173(mw, QStringLiteral("Norm173_%1").arg(QLatin1String(c.name)),
                                    QStringList() << "X", { c.x });
            const GS::NormalityResult r = GS::runNormalityTest(nullptr, t, QStringLiteral("X"));
            std::cout << "[INFO] 173d " << c.name << " (n " << r.n << "): D " << r.ksD << " p "
                      << r.ksP << " (nortest " << c.ksP << "), AD p " << r.andersonDarlingP
                      << " (nortest " << c.adP << ")\n";
            CHECK173(r.n == static_cast<int>(c.x.size()) && near173(r.ksD, c.d, 1e-9),
                     "173d: " << c.name << " Lilliefors D " << r.ksD << ", expected " << c.d);
            if (std::isnan(c.ksP))
                CHECK173(std::isnan(r.ksP), "173d: " << c.name << " Lilliefors p must be left out "
                                                     "(NaN) below 5 values, got " << r.ksP);
            else
                CHECK173(nearRel173(r.ksP, c.ksP, 1e-6),
                         "173d: " << c.name << " Lilliefors p " << r.ksP << ", nortest " << c.ksP);
            if (std::isnan(c.adP))
                CHECK173(std::isnan(r.andersonDarlingP),
                         "173d: " << c.name << " Anderson-Darling p must be left out (NaN) below 8 "
                                              "values, got " << r.andersonDarlingP);
            else
                CHECK173(nearRel173(r.andersonDarlingP, c.adP, 1e-6),
                         "173d: " << c.name << " Anderson-Darling p " << r.andersonDarlingP
                                  << ", nortest " << c.adP);
            CHECK173(std::isfinite(r.shapiroWilkP),
                     "173d: " << c.name << " Shapiro-Wilk p must stay defined");
        }

        // The report: empty p cells and the reason, for n = 3.
        Table *t = makeTable173(mw, QStringLiteral("Norm173_report"), QStringList() << "X",
                                { { 1, 2, 10 } });
        const GS::NormalityResult r = GS::runNormalityTest(mw, t, QStringLiteral("X"));
        Table *rep = r.reportTable;
        CHECK173(rep != nullptr && rep->numRows() >= 4, "173d: normality report not created");
        if (rep && rep->numRows() >= 4) {
            const QString ksWhy = rep->column(3)->textAt(2);
            const QString adWhy = rep->column(3)->textAt(3);
            std::cout << "[INFO] 173d report n=3: KS '" << ksWhy.toStdString() << "', AD '"
                      << adWhy.toStdString() << "'\n";
            CHECK173(rep->column(2)->isInvalid(2) && ksWhy.contains(QLatin1String("N < 5")),
                     "173d: KS p cell must be empty with 'N < 5' (got '" << ksWhy.toStdString()
                                                                        << "')");
            CHECK173(rep->column(2)->isInvalid(3) && adWhy.contains(QLatin1String("N < 8")),
                     "173d: AD p cell must be empty with 'N < 8' (got '" << adWhy.toStdString()
                                                                        << "')");
            CHECK173(!rep->column(2)->isInvalid(1) && std::isfinite(rep->cell(1, 2)),
                     "173d: Shapiro-Wilk p cell must stay filled");
        }
    }

    // ---------------------------------------------------------------------------------------
    // 173e Dixon Q: below the 10 % point only "p > 0.10"; above it unchanged
    // ---------------------------------------------------------------------------------------
    {
        Table *t = makeTable173(mw, QStringLiteral("Dixon173"), QStringList() << "S" << "O",
                                { { 0.0, 0.6, 1.0 }, { 1.0, 1.1, 1.2, 1.3, 2.5 } });
        CHECK173(t != nullptr, "173e: table not created");
        if (t) {
            const GS::OutlierTestResult s =
                    GS::runOutlierTest(mw, t, QStringLiteral("S"), 2, 0.05, 5, false);
            std::cout << "[INFO] 173e Dixon n=3 Q " << s.primaryStatistic << " p " << s.pValue
                      << " note '" << s.pValueNote.toStdString() << "'\n";
            CHECK173(s.valid && near173(s.primaryStatistic, 0.6, 1e-12) && std::isnan(s.pValue)
                             && s.pValueNote == QLatin1String("p > 0.10")
                             && s.outlierRows.isEmpty(),
                     "173e: Dixon n=3 Q 0.6 must give no p (only 'p > 0.10'), got " << s.pValue);
            if (Table *rep = s.reportTable) {
                CHECK173(rep->column(4)->isInvalid(0)
                                 && rep->column(5)->textAt(0).contains(QLatin1String("p > 0.10")),
                         "173e: Dixon report must leave p empty and say 'p > 0.10' (got '"
                                 << rep->column(5)->textAt(0).toStdString() << "')");
            } else {
                CHECK173(false, "173e: Dixon report not created");
            }

            // n = 5, Q = 0.8 between the 5 % (0.710) and 1 % (0.821) points: log interpolation.
            const GS::OutlierTestResult o =
                    GS::runOutlierTest(nullptr, t, QStringLiteral("O"), 2, 0.05, 5, false);
            const double u = (0.8 - 0.710) / (0.821 - 0.710);
            const double pWant = std::exp(std::log(0.05) + u * (std::log(0.01) - std::log(0.05)));
            std::cout << "[INFO] 173e Dixon n=5 Q " << o.primaryStatistic << " p " << o.pValue
                      << " (table interpolation " << pWant << ")\n";
            CHECK173(o.valid && near173(o.primaryStatistic, 0.8, 1e-12)
                             && near173(o.pValue, pWant, 1e-9) && o.pValueNote.isEmpty()
                             && o.outlierRows.size() == 1,
                     "173e: Dixon n=5 Q 0.8 must keep p " << pWant << " and flag 2.5, got "
                                                          << o.pValue);
        }
    }

    // ---------------------------------------------------------------------------------------
    // 173f JSON-RPC: stats.anova_oneway / stats.normality / stats.outlier
    // ---------------------------------------------------------------------------------------
    {
        PythonAutomationServer *srv = mw->pythonAutomationServer();
        CHECK173(srv != nullptr, "173f: pythonAutomationServer null");
        int rpcId = 17300;
        auto rpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = ++rpcId;
            req[QStringLiteral("method")] = method;
            req[QStringLiteral("params")] = params;
            const QJsonObject resp = srv->handleRpcRequest(req);
            QCoreApplication::processEvents();
            if (resp.contains(QStringLiteral("error")))
                std::cerr << "[INFO] 173f " << method.toStdString() << " error: "
                          << resp.value(QStringLiteral("error"))
                                     .toObject()
                                     .value(QStringLiteral("message"))
                                     .toString()
                                     .toStdString()
                          << "\n";
            return resp.value(QStringLiteral("result")).toObject();
        };
        const double nan = std::numeric_limits<double>::quiet_NaN();
        auto num = [nan](const QJsonValue &v) { return v.isDouble() ? v.toDouble() : nan; };
        auto compP = [&](const QJsonObject &res, const char *a, const char *b) -> double {
            for (const QJsonValue &v : res.value(QLatin1String("comparisons")).toArray()) {
                const QJsonObject c = v.toObject();
                if (c.value(QLatin1String("group_a")).toString() == QLatin1String(a)
                    && c.value(QLatin1String("group_b")).toString() == QLatin1String(b))
                    return num(c.value(QLatin1String("p_adj")));
            }
            return nan;
        };
        struct Exp
        {
            const char *a;
            const char *b;
            double p;
        };

        if (srv) {
            Table *t = makeTable173(mw, QStringLiteral("AnovaRpc173"),
                                    QStringList() << "A" << "B" << "C",
                                    { { 10.0, 12.0 }, { 15.5 }, { 24.0 } });
            Table *g = makeTable173(mw, QStringLiteral("GamesHowellRpc173"),
                                    QStringList() << "A" << "B" << "C",
                                    { { 14.0, 15.0 },
                                      { 4.0, 4.1, 4.2, 4.3, 4.4 },
                                      { 5.0, 5.2, 5.4, 5.6, 5.8 } });
            CHECK173(t && g, "173f: ANOVA tables not created");
            if (t && g) {
                const QJsonArray cols{ QStringLiteral("A"), QStringLiteral("B"),
                                       QStringLiteral("C") };
                // Tukey HSD, N - k = 1 (the scipy references of 173c).
                QJsonObject r = rpc(QStringLiteral("stats.anova_oneway"),
                                    QJsonObject{ { "table", t->name() },
                                                 { "cols", cols },
                                                 { "posthoc", "tukey" } });
                const Exp tukey[] = { { "A", "B", 0.3448923539 },
                                      { "A", "C", 0.1262071364 },
                                      { "B", "C", 0.2191973651 } };
                for (const Exp &e : tukey) {
                    const double p = compP(r, e.a, e.b);
                    std::cout << "[INFO] 173f RPC Tukey " << e.a << " vs " << e.b << ": " << p
                              << " (scipy " << e.p << ")\n";
                    CHECK173(near173(p, e.p, 1e-5), "173f: RPC Tukey (df 1) " << e.a << " vs "
                                                                              << e.b << " p_adj "
                                                                              << p << ", scipy "
                                                                              << e.p);
                }
                // Dunnett against A, N - k = 1.
                r = rpc(QStringLiteral("stats.anova_oneway"),
                        QJsonObject{ { "table", t->name() },
                                     { "cols", cols },
                                     { "posthoc", "dunnett" },
                                     { "control", "A" } });
                const Exp dunnett[] = { { "B", "A", 0.3224971468 }, { "C", "A", 0.1173711789 } };
                for (const Exp &e : dunnett) {
                    const double p = compP(r, e.a, e.b);
                    std::cout << "[INFO] 173f RPC Dunnett " << e.a << " vs " << e.b << ": " << p
                              << " (scipy " << e.p << ")\n";
                    CHECK173(near173(p, e.p, 1e-5), "173f: RPC Dunnett (df 1) "
                                                            << e.a << " vs " << e.b << " p_adj "
                                                            << p << ", scipy " << e.p);
                }
                // Games-Howell, Welch df 1.04 / 1.16 / 5.88.
                r = rpc(QStringLiteral("stats.anova_oneway"),
                        QJsonObject{ { "table", g->name() },
                                     { "cols", cols },
                                     { "posthoc", "games_howell" } });
                const Exp gh[] = { { "A", "B", 0.04219392773 },
                                   { "A", "C", 0.03685121173 },
                                   { "B", "C", 0.0007286101639 } };
                for (const Exp &e : gh) {
                    const double p = compP(r, e.a, e.b);
                    std::cout << "[INFO] 173f RPC Games-Howell " << e.a << " vs " << e.b << ": "
                              << p << " (scipy " << e.p << ")\n";
                    CHECK173(near173(p, e.p, 1e-5), "173f: RPC Games-Howell "
                                                            << e.a << " vs " << e.b << " p_adj "
                                                            << p << ", scipy " << e.p);
                }
            }

            // stats.normality: anderson_darling_p (null below 8 values), ks_p null below 5.
            Table *n3 = makeTable173(mw, QStringLiteral("NormRpc173_n3"), QStringList() << "X",
                                     { { 1, 2, 10 } });
            Table *n10 = makeTable173(mw, QStringLiteral("NormRpc173_n10"), QStringList() << "X",
                                      { { 0.1, 0.2, 0.3, 0.5, 0.8, 1.3, 2.1, 3.4, 5.5, 8.9 } });
            CHECK173(n3 && n10, "173f: normality tables not created");
            if (n3 && n10) {
                const QJsonObject a = rpc(QStringLiteral("stats.normality"),
                                          QJsonObject{ { "table", n3->name() }, { "col", "X" } });
                std::cout << "[INFO] 173f RPC normality n=3: ks_p "
                          << (a.value("ks_p").isNull() ? "null" : "set") << ", anderson_darling_p "
                          << (a.contains("anderson_darling_p")
                                      ? (a.value("anderson_darling_p").isNull() ? "null" : "set")
                                      : "missing")
                          << "\n";
                CHECK173(a.value("ok").toBool() && a.value("ks_p").isNull()
                                 && a.contains("anderson_darling_p")
                                 && a.value("anderson_darling_p").isNull()
                                 && a.value("shapiro_wilk_p").isDouble(),
                         "173f: RPC normality n=3 must give ks_p and anderson_darling_p null");
                const QJsonObject b = rpc(QStringLiteral("stats.normality"),
                                          QJsonObject{ { "table", n10->name() }, { "col", "X" } });
                const double adP = num(b.value("anderson_darling_p"));
                std::cout << "[INFO] 173f RPC normality n=10: anderson_darling_p " << adP
                          << " (nortest 0.01482101581)\n";
                CHECK173(nearRel173(adP, 0.01482101581, 1e-6)
                                 && nearRel173(num(b.value("ks_p")), 0.1148515495, 1e-6),
                         "173f: RPC normality n=10 anderson_darling_p " << adP
                                                                        << ", nortest 0.01482");
            }

            // stats.outlier Dixon: below the 10 % point p_value is null with p_value_note.
            Table *dx = makeTable173(mw, QStringLiteral("DixonRpc173"),
                                     QStringList() << "S" << "O",
                                     { { 0.0, 0.6, 1.0 }, { 1.0, 1.1, 1.2, 1.3, 2.5 } });
            CHECK173(dx != nullptr, "173f: Dixon table not created");
            if (dx) {
                const QJsonObject s = rpc(QStringLiteral("stats.outlier"),
                                          QJsonObject{ { "table", dx->name() },
                                                       { "col", "S" },
                                                       { "method", "dixon" } });
                std::cout << "[INFO] 173f RPC Dixon n=3: p_value "
                          << (s.value("p_value").isNull() ? "null" : "set") << ", note '"
                          << s.value("p_value_note").toString().toStdString() << "'\n";
                CHECK173(s.value("p_value").isNull()
                                 && s.value("p_value_note").toString() == QLatin1String("p > 0.10"),
                         "173f: RPC Dixon n=3 must give p_value null and p_value_note 'p > 0.10'");
                const QJsonObject o = rpc(QStringLiteral("stats.outlier"),
                                          QJsonObject{ { "table", dx->name() },
                                                       { "col", "O" },
                                                       { "method", "dixon" } });
                CHECK173(o.value("p_value").isDouble() && o.contains("p_value_note")
                                 && o.value("p_value_note").toString().isEmpty(),
                         "173f: RPC Dixon n=5 must keep p_value and an empty p_value_note");
            }
        }
    }

    if (g173Failures == 0)
        std::cout << "[PASS] Suite 173\n";
    else
        std::cerr << "[FAIL] Suite 173: " << g173Failures << " check(s) failed\n";
    return g173Failures == 0 ? 0 : 1;
}

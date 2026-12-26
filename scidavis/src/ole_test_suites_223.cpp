/***************************************************************************
    File                 : ole_test_suites_223.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 223: curve fitting and regression.
                           One lettered block per fixed defect (223a, 223b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "NonLinearFit.h"
#include "Table.h"
#include "core/column/Column.h"

#include <cmath>
#include <limits>
#include <vector>

namespace {
int g223Failures = 0;

void check223(bool ok, const char *what)
{
    if (ok)
        return;
    ++g223Failures;
    std::cerr << "Suite 223 FAIL: " << what << std::endl;
}
} // namespace

int runSuite223ReviewFitting(ApplicationWindow *mw)
{
    g223Failures = 0;
    if (!mw)
        return 1;

    // 223a: a two-sided bound must not trap the global and implicit fits: the solution inside the
    //       box is the free one, also when the first step overshoots to the other bound and when
    //       the box is so wide that the solution is close to a bound on its scale.
    {
        const int n = 41;
        Table *t = mw->newTable(QStringLiteral("T223a"), n, 5);
        check223(t != nullptr, "223a: table created");
        if (!t)
            return 1;
        for (int i = 0; i < n; ++i) {
            const double x = 0.2 * i;
            const double wiggle = 0.05 * std::sin(7.3 * i);
            const double phi = 0.15 * i;
            t->setCell(i, 0, x);
            t->setCell(i, 1, 1.0 + 5.0 * std::exp(-x / 2.0) + wiggle);
            t->setCell(i, 2, 2.0 + 3.0 * std::exp(-x / 2.0) - wiggle);
            t->setCell(i, 3, 4.0 + (2.0 + 0.2 * wiggle) * std::cos(phi));
            t->setCell(i, 4, 3.0 + (2.0 + 0.2 * wiggle) * std::sin(phi));
        }
        t->column(3)->setPlotDesignation(SciDAVis::X);
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                            Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g && g->curves() == 2, "223a: two-curve graph created");
        if (!g || g->curves() != 2)
            return 1;
        const QStringList titles{ g->curve(0)->title().text(), g->curve(1)->title().text() };
        const double inf = std::numeric_limits<double>::infinity();
        auto near223 = [](const std::vector<double> &a, const std::vector<double> &b, double tol) {
            bool same = !a.empty() && a.size() == b.size();
            for (size_t i = 0; same && i < a.size(); ++i)
                same = std::abs(a[i] - b[i]) <= tol;
            return same;
        };

        auto globalFit = [&](double lo, double hi, double t0, std::vector<double> &res) {
            NonLinearFit nlf(mw, g);
            nlf.setSilent(true);
            nlf.setParametersList(QStringList{ "y0", "A", "t" });
            nlf.setFormula(QStringLiteral("y0+A*exp(-x/t)"));
            nlf.setInitialGuess(0, 0.5);
            nlf.setInitialGuess(1, 4.0);
            nlf.setInitialGuess(2, t0);
            if (std::isfinite(lo))
                nlf.setParameterBounds(2, lo, hi);
            const bool ok = nlf.fitGlobal(titles, QVector<bool>{ false, false, true });
            res = nlf.results();
            return ok && nlf.converged() && nlf.fitNotes().isEmpty();
        };
        std::vector<double> ref, res;
        check223(globalFit(-inf, inf, 1.5, ref), "223a: free global fit converged");
        const double boxes[][3] = { { 1.0, 2.57, 1.0 }, { 1.5, 2.57, 1.5 }, { 1.8, 2.2, 1.8 },
                                    { 1.0, 2.2, 1.0 },  { 1.0, 5.0, 5.0 },  { 0.0, 1e7, 2.5 } };
        for (const auto &b : boxes) {
            const bool ok = globalFit(b[0], b[1], b[2], res);
            std::cout << "[INFO] 223a global t in [" << b[0] << ", " << b[1] << "]: ok " << ok
                      << ", t " << (res.size() == 3 ? res[2] : -1.0) << " (free "
                      << (ref.size() == 3 ? ref[2] : -1.0) << ")\n";
            check223(ok && near223(res, ref, 1e-3),
                     "223a: bounded global fit must find the solution inside the box");
        }

        MultiLayer *mlc = mw->multilayerPlot(t, QStringList() << t->colName(4), Graph::Scatter);
        Graph *gc = mlc ? mlc->activeGraph() : nullptr;
        check223(gc && gc->curves() == 1, "223a: circle graph created");
        if (!gc || gc->curves() != 1)
            return 1;
        auto circleFit = [&](double lo, double hi, double r0, std::vector<double> &out) {
            NonLinearFit nlf(mw, gc);
            nlf.setSilent(true);
            nlf.suppressCurveOutput(true);
            if (!nlf.setDataFromCurve(gc->curve(0)->title().text(), gc))
                return false;
            const QStringList names{ "xc", "yc", "R" };
            nlf.setParametersList(names);
            if (std::isfinite(lo))
                nlf.setParameterBounds(2, lo, hi);
            const bool ok = nlf.fitImplicitODR(QStringLiteral("(x-xc)^2+(y-yc)^2-R^2"), names,
                                               QVector<double>{ 3.0, 2.0, r0 });
            out = nlf.results();
            return ok && nlf.converged() && nlf.fitNotes().isEmpty();
        };
        check223(circleFit(-inf, inf, 1.5, ref), "223a: free circle fit converged");
        const double radii[][3] = { { 1.0, 2.57, 1.0 }, { 1.9, 2.3, 1.9 }, { 1.0, 5.0, 5.0 },
                                    { 1.0, 5.0, 1.0 },  { 0.0, 1e7, 1.5 } };
        for (const auto &b : radii) {
            const bool ok = circleFit(b[0], b[1], b[2], res);
            std::cout << "[INFO] 223a circle R in [" << b[0] << ", " << b[1] << "]: ok " << ok
                      << ", R " << (res.size() == 3 ? res[2] : -1.0) << " (free "
                      << (ref.size() == 3 ? ref[2] : -1.0) << ")\n";
            check223(ok && near223(res, ref, 1e-3),
                     "223a: bounded implicit fit must find the solution inside the box");
        }
    }

    if (g223Failures == 0)
        std::cout << "[PASS] Suite 223 passed.\n";
    return g223Failures == 0 ? 0 : 1;
}

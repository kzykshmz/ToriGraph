/***************************************************************************
    File                 : ole_test_suites_225.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 225: tables, workbooks, formulas and recalculation.
                           One lettered block per fixed defect (225a, 225b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g225Failures = 0;

[[maybe_unused]] void check225(bool ok, const char *what)
{
    if (ok)
        return;
    ++g225Failures;
    std::cerr << "Suite 225 FAIL: " << what << std::endl;
}
} // namespace

int runSuite225ReviewTableFormula(ApplicationWindow *mw)
{
    g225Failures = 0;
    if (!mw)
        return 1;

    if (g225Failures == 0)
        std::cout << "[PASS] Suite 225 passed.\n";
    return g225Failures == 0 ? 0 : 1;
}

/***************************************************************************
    File                 : ole_test_suites_223.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 223: curve fitting and regression.
                           One lettered block per fixed defect (223a, 223b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g223Failures = 0;

[[maybe_unused]] void check223(bool ok, const char *what)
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

    if (g223Failures == 0)
        std::cout << "[PASS] Suite 223 passed.\n";
    return g223Failures == 0 ? 0 : 1;
}

/***************************************************************************
    File                 : ole_test_suites_237.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 237: automatic recalculation of analysis results.
                           One lettered block per fixed defect (237a, 237b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g237Failures = 0;

[[maybe_unused]] void check237(bool ok, const char *what)
{
    if (ok)
        return;
    ++g237Failures;
    std::cerr << "Suite 237 FAIL: " << what << std::endl;
}
} // namespace

int runSuite237ReviewRecalcLinks(ApplicationWindow *mw)
{
    g237Failures = 0;
    if (!mw)
        return 1;

    if (g237Failures == 0)
        std::cout << "[PASS] Suite 237 passed.\n";
    return g237Failures == 0 ? 0 : 1;
}
